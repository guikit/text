#include "guikit/backend/text_engine.hpp"
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_LCD_FILTER_H
#include FT_SYNTHESIS_H
#include "guikit/backend/text_compositor.hpp"
#include "guikit/core/assets.hpp"
#include "keel/math.h"
#include "keel/utf8.h"
#include "synthetic_glyphs.hpp"

namespace guikit {

namespace {

[[nodiscard]] inline FT_Library AsLibrary(const keel::UniquePtr<TextEngine::BackendState>& ptr) noexcept {
    return reinterpret_cast<FT_Library>(ptr.get());
}

[[nodiscard]] inline FT_Face AsFace(const keel::UniquePtr<TextEngine::FaceHandle>& ptr) noexcept {
    return reinterpret_cast<FT_Face>(ptr.get());
}

[[nodiscard]] inline keel::UniquePtr<TextEngine::BackendState> WrapFtLibrary(FT_Library lib) noexcept {
    return keel::UniquePtr<TextEngine::BackendState>::from_raw(
        reinterpret_cast<TextEngine::BackendState*>(lib),
        +[](void* raw, keel::Allocator*) noexcept {
            FT_Done_FreeType(static_cast<FT_Library>(raw));
        }
    );
}

[[nodiscard]] inline keel::UniquePtr<TextEngine::FaceHandle> WrapFtFace(FT_Face face) noexcept {
    return keel::UniquePtr<TextEngine::FaceHandle>::from_raw(
        reinterpret_cast<TextEngine::FaceHandle*>(face),
        +[](void* raw, keel::Allocator*) noexcept {
            FT_Done_Face(static_cast<FT_Face>(raw));
        }
    );
}

[[nodiscard]] constexpr keel::usize StyleToSlot(FontStyle style) noexcept {
    const auto idx = keel::as<keel::usize>(style);
    return (idx < 5u) ? idx : 0u;
}

[[nodiscard]] constexpr keel::u16 QuantizeSizeQ4(keel::f32 scaledFontSizePx) noexcept {
    return keel::as<keel::u16>(keel::clamp(keel::round_i32(scaledFontSizePx * 4.0f), 4, 2048));
}

[[nodiscard]] constexpr keel::u8 PackGlyphFlags(
    FontHinting hinting,
    bool subpixel,
    keel::u8 phase,
    bool synthBold,
    bool synthItalic
) noexcept {
    keel::u8 f = keel::as<keel::u8>(keel::as<keel::u8>(hinting) & 0x03u);
    if (subpixel) f |= (1u << 2);
    f |= keel::as<keel::u8>((phase & 0x03u) << 3);
    if (synthBold) f |= (1u << 5);
    if (synthItalic) f |= (1u << 6);
    return f;
}

[[nodiscard]] constexpr bool UsesSubpixelPhase(FontHinting hinting) noexcept {
    return TextCompositor::ResolveEffectiveHinting(hinting, 1.0f) != FontHinting::Normal;
}

} // namespace

keel::StringRef TextEngine::BackendName() noexcept {
    return "freetype";
}

TextEngine::TextEngine() noexcept {
    FT_Library lib = nullptr;
    if (FT_Init_FreeType(&lib) != 0) {
        m_backend = nullptr;
        return;
    }
    m_backend = WrapFtLibrary(lib);
    // Configure 5-tap balanced LCD filter when ClearType subpixel rendering is enabled;
    // on modern Harmony LCD builds this returns FT_Err_Unimplemented_Feature and is safely ignored.
    keel::discard(FT_Library_SetLcdFilter(lib, FT_LCD_FILTER_DEFAULT));
}

TextEngine::~TextEngine() noexcept {
    TrimCaches();
    ClearFallbackFonts();
    for (auto& slot : m_faces) {
        slot.face.reset();
        slot.ownedData = keel::Array<keel::u8>{};
        slot.staticData = nullptr;
        slot.staticSize = 0;
    }
    m_backend.reset();
}

bool TextEngine::AddFallbackFontMemory(keel::ArrayRef<keel::u8> data, bool copyData) {
    if (!m_backend || data.empty() || m_fallbackFaces.size() >= kMaxFallbackFonts) {
        return false;
    }
    keel::Array<keel::u8> newOwned;
    const keel::u8* bufPtr = data.data();
    const keel::usize bufSize = data.size();
    if (copyData) {
        newOwned.resize(bufSize);
        keel::mem_copy(newOwned.data(), bufPtr, bufSize);
        bufPtr = newOwned.data();
    }
    FT_Face newFace = nullptr;
    const FT_Error err = FT_New_Memory_Face(
        AsLibrary(m_backend),
        reinterpret_cast<const FT_Byte*>(bufPtr),
        keel::as<FT_Long>(bufSize),
        0,
        &newFace
    );
    if (err != 0 || !newFace) {
        return false;
    }
    keel::discard(FT_Select_Charmap(newFace, FT_ENCODING_UNICODE));
    FaceSlot slot{};
    slot.ownedData = keel::move(newOwned);
    slot.face = WrapFtFace(newFace);
    slot.staticData = copyData ? nullptr : data.data();
    slot.staticSize = copyData ? 0u : bufSize;
    slot.currentSizeQ4 = 0u;
    m_fallbackFaces.push_back(keel::move(slot));
    TrimCaches();
    return true;
}

void TextEngine::ClearFallbackFonts() noexcept {
    if (m_fallbackFaces.empty()) {
        return;
    }
    m_fallbackFaces.clear();
    TrimCaches();
}

bool TextEngine::ResolveCodepointFace(
    keel::u32 codepoint,
    const ResolvedFace& primary,
    ResolvedFace& outFace,
    keel::u32& outGlyphIndex
) noexcept {
    outFace = primary;
    outGlyphIndex = 0u;
    if (!primary.slot || !primary.slot->face) {
        return false;
    }
    const keel::u32 primaryIdx = FT_Get_Char_Index(AsFace(primary.slot->face), codepoint);
    if (primaryIdx != 0u) {
        outGlyphIndex = primaryIdx;
        return true;
    }
    for (keel::usize i = 0; i < m_fallbackFaces.size(); ++i) {
        FaceSlot& fb = m_fallbackFaces[i];
        if (!fb.face) continue;
        const keel::u32 fbIdx = FT_Get_Char_Index(AsFace(fb.face), codepoint);
        if (fbIdx != 0u) {
            outFace.slot = &fb;
            outFace.slotIndex = keel::as<keel::u8>(kFontStyleCount + i);
            outFace.synthBold = primary.synthBold;
            outFace.synthItalic = primary.synthItalic;
            outGlyphIndex = fbIdx;
            return true;
        }
    }
    const keel::usize crossIdx = (primary.slotIndex == StyleToSlot(FontStyle::Monospace))
        ? StyleToSlot(FontStyle::Regular)
        : StyleToSlot(FontStyle::Monospace);
    if (m_faces[crossIdx].face != nullptr) {
        const keel::u32 crossGlyph = FT_Get_Char_Index(AsFace(m_faces[crossIdx].face), codepoint);
        if (crossGlyph != 0u) {
            outFace.slot = &m_faces[crossIdx];
            outFace.slotIndex = keel::as<keel::u8>(crossIdx);
            outFace.synthBold = primary.synthBold;
            outFace.synthItalic = primary.synthItalic;
            outGlyphIndex = crossGlyph;
            return true;
        }
    }
    if (detail::HasSyntheticGlyph(codepoint)) {
        outFace.slot = nullptr;
        outFace.slotIndex = detail::kSyntheticGlyphSlotIndex;
        outFace.synthBold = primary.synthBold;
        outFace.synthItalic = primary.synthItalic;
        outGlyphIndex = codepoint;
        return true;
    }
    return false;
}

bool TextEngine::LoadFontMemory(keel::ArrayRef<keel::u8> data, FontStyle style, bool copyData) {
    if (!m_backend || data.empty()) {
        return false;
    }

    const keel::usize idx = StyleToSlot(style);
    FaceSlot& slot = m_faces[idx];

    keel::Array<keel::u8> newOwned;
    const keel::u8* bufPtr = data.data();
    const keel::usize bufSize = data.size();
    if (copyData) {
        newOwned.resize(bufSize);
        keel::mem_copy(newOwned.data(), bufPtr, bufSize);
        bufPtr = newOwned.data();
    }

    FT_Face newFace = nullptr;
    const FT_Error err = FT_New_Memory_Face(
        AsLibrary(m_backend),
        reinterpret_cast<const FT_Byte*>(bufPtr),
        keel::as<FT_Long>(bufSize),
        0,
        &newFace
    );
    if (err != 0 || !newFace) {
        return false;
    }

    keel::discard(FT_Select_Charmap(newFace, FT_ENCODING_UNICODE));

    slot.face.reset();
    slot.ownedData = keel::move(newOwned);
    slot.face = WrapFtFace(newFace);
    slot.staticData = copyData ? nullptr : data.data();
    slot.staticSize = copyData ? 0u : bufSize;
    slot.currentSizeQ4 = 0u;

    TrimCaches();
    return true;
}

bool TextEngine::LoadDefaultEmbeddedFonts() {
    if (!m_backend) {
        return false;
    }
    struct DefaultFontSlot {
        keel::StringRef path;
        FontStyle style;
    };
    static constexpr DefaultFontSlot kDefaults[] = {
        {"assets/fonts/Roboto-Regular.ttf", FontStyle::Regular},
        {"assets/fonts/Roboto-Bold.ttf", FontStyle::Bold},
        {"assets/fonts/Roboto-Italic.ttf", FontStyle::Italic},
        {"assets/fonts/Roboto-BoldItalic.ttf", FontStyle::BoldItalic},
        {"assets/fonts/JetBrainsMono-Regular.ttf", FontStyle::Monospace},
    };
    bool loadedRegular = false;
    for (const auto& entry : kDefaults) {
        if (const auto asset = Assets::Find(entry.path); asset && !asset->Empty()) {
            const bool ok = LoadFontMemory(asset->Bytes(), entry.style, /*copyData=*/false);
            if (ok && entry.style == FontStyle::Regular) {
                loadedRegular = true;
            }
        }
    }
    return loadedRegular || HasFontForStyle(FontStyle::Regular);
}

bool TextEngine::GetFontMetrics(
    keel::f32 scaledFontSizePx,
    FontStyle style,
    FontHinting hinting,
    FontMetrics& outMetrics
) {
    outMetrics = FontMetrics{};
    if (scaledFontSizePx <= 0.0f) {
        return false;
    }
    const ResolvedFace rf = ResolveFace(style);
    if (!rf.slot) {
        return false;
    }
    const keel::u16 sizeQ4 = QuantizeSizeQ4(scaledFontSizePx);
    if (!EnsureFaceSize(*rf.slot, sizeQ4)) {
        return false;
    }
    FT_Face face = AsFace(rf.slot->face);
    if (face->units_per_EM > 0u && face->ascender > face->descender) {
        const keel::f32 scale = scaledFontSizePx / keel::as<keel::f32>(face->units_per_EM);
        outMetrics.ascentPx = keel::as<keel::f32>(face->ascender) * scale;
        outMetrics.descentPx = keel::as<keel::f32>(-face->descender) * scale;
        outMetrics.lineHeightPx = keel::as<keel::f32>(face->ascender - face->descender) * scale;
    } else {
        outMetrics.ascentPx = keel::as<keel::f32>(face->size->metrics.ascender) / 64.0f;
        outMetrics.descentPx = keel::as<keel::f32>(-face->size->metrics.descender) / 64.0f;
        outMetrics.lineHeightPx = scaledFontSizePx * 1.25f;
    }
    const keel::u8 hintBits = keel::as<keel::u8>(hinting);
    if (rf.slot->capCacheValid && rf.slot->capCacheSizeQ4 == sizeQ4 && rf.slot->capCacheHinting == hintBits) {
        outMetrics.capHeightPx = rf.slot->capCacheBearingYPx;
    } else {
        const keel::u32 capIdx = FT_Get_Char_Index(face, keel::as<keel::u32>('H'));
        if (capIdx != 0u) {
            const GlyphEntry& capG = ResolveGlyph(rf, capIdx, sizeQ4, hinting, false, 0u);
            const keel::f32 capH = (!capG.empty && capG.height > 0u)
                ? keel::as<keel::f32>(capG.height)
                : (scaledFontSizePx * 0.72f);
            const keel::f32 capBearing = (capG.bearingY > 0)
                ? keel::as<keel::f32>(capG.bearingY)
                : (scaledFontSizePx * 0.72f);
            rf.slot->capCacheSizeQ4 = sizeQ4;
            rf.slot->capCacheHinting = hintBits;
            rf.slot->capCacheHeightPx = capH;
            rf.slot->capCacheBearingYPx = capBearing;
            rf.slot->capCacheValid = true;
            outMetrics.capHeightPx = capBearing;
        } else {
            outMetrics.capHeightPx = scaledFontSizePx * 0.72f;
        }
    }
    return true;
}

keel::f32 TextEngine::GetKerningPx(
    keel::u32 prevCodepoint,
    keel::u32 codepoint,
    keel::f32 scaledFontSizePx,
    FontStyle style,
    FontHinting hinting
) {
    if (prevCodepoint == 0u || codepoint == 0u || scaledFontSizePx <= 0.0f) {
        return 0.0f;
    }
    const ResolvedFace rf = ResolveFace(style);
    if (!rf.slot) {
        return 0.0f;
    }
    const keel::u16 sizeQ4 = QuantizeSizeQ4(scaledFontSizePx);
    if (!EnsureFaceSize(*rf.slot, sizeQ4)) {
        return 0.0f;
    }
    FT_Face face = AsFace(rf.slot->face);
    if (FT_HAS_KERNING(face) == 0) {
        return 0.0f;
    }
    const keel::u32 g1 = FT_Get_Char_Index(face, prevCodepoint);
    const keel::u32 g2 = FT_Get_Char_Index(face, codepoint);
    if (g1 == 0u || g2 == 0u) {
        return 0.0f;
    }
    const FT_UInt kernMode = UsesSubpixelPhase(hinting) ? FT_KERNING_UNFITTED : FT_KERNING_DEFAULT;
    FT_Vector kern{};
    if (FT_Get_Kerning(face, g1, g2, kernMode, &kern) != 0) {
        return 0.0f;
    }
    return keel::as<keel::f32>(kern.x) / 64.0f;
}

bool TextEngine::RasterizeCodepoint(
    keel::u32 codepoint,
    keel::f32 scaledFontSizePx,
    FontStyle style,
    FontHinting hinting,
    bool subpixel,
    keel::u8 phase,
    RasterizedGlyph& outGlyph
) {
    outGlyph = RasterizedGlyph{};
    if (scaledFontSizePx <= 0.0f) {
        return false;
    }
    const ResolvedFace rf = ResolveFace(style);
    if (!rf.slot) {
        return false;
    }
    const keel::u16 sizeQ4 = QuantizeSizeQ4(scaledFontSizePx);
    ResolvedFace glyphFace{};
    keel::u32 glyphIdx = 0u;
    keel::discard(ResolveCodepointFace(codepoint, rf, glyphFace, glyphIdx));
    if (glyphFace.slotIndex != detail::kSyntheticGlyphSlotIndex) {
        if (!glyphFace.slot || !EnsureFaceSize(*glyphFace.slot, sizeQ4)) {
            return false;
        }
    }
    const GlyphEntry& g = ResolveGlyph(glyphFace, glyphIdx, sizeQ4, hinting, subpixel, phase);
    outGlyph.bitmap = g.bitmap.empty() ? nullptr : g.bitmap.data();
    outGlyph.width = g.width;
    outGlyph.height = g.height;
    outGlyph.strideBytes = g.strideBytes;
    outGlyph.bearingX = g.bearingX;
    outGlyph.bearingY = g.bearingY;
    outGlyph.advancePx = g.advancePx;
    outGlyph.isSubpixel = g.isSubpixel;
    outGlyph.empty = g.empty;
    return true;
}

bool TextEngine::HasFontForStyle(FontStyle style) const noexcept {
    if (!m_backend) return false;
    const keel::usize idx = StyleToSlot(style);
    if (m_faces[idx].face != nullptr) return true;
    if (style == FontStyle::BoldItalic) {
        if (m_faces[StyleToSlot(FontStyle::Bold)].face != nullptr ||
            m_faces[StyleToSlot(FontStyle::Italic)].face != nullptr) {
            return true;
        }
    }
    return m_faces[0].face != nullptr;
}

TextEngine::ResolvedFace TextEngine::ResolveFace(FontStyle style) noexcept {
    const keel::usize idx = StyleToSlot(style);
    if (m_faces[idx].face != nullptr) {
        return ResolvedFace{
            .slot = &m_faces[idx],
            .slotIndex = keel::as<keel::u8>(idx),
            .synthBold = false,
            .synthItalic = false
        };
    }

    if (style == FontStyle::BoldItalic) {
        const keel::usize boldIdx = StyleToSlot(FontStyle::Bold);
        if (m_faces[boldIdx].face != nullptr) {
            return ResolvedFace{
                .slot = &m_faces[boldIdx],
                .slotIndex = keel::as<keel::u8>(boldIdx),
                .synthBold = false,
                .synthItalic = true
            };
        }
        const keel::usize italIdx = StyleToSlot(FontStyle::Italic);
        if (m_faces[italIdx].face != nullptr) {
            return ResolvedFace{
                .slot = &m_faces[italIdx],
                .slotIndex = keel::as<keel::u8>(italIdx),
                .synthBold = true,
                .synthItalic = false
            };
        }
    }

    if (m_faces[0].face != nullptr) {
        return ResolvedFace{
            .slot = &m_faces[0],
            .slotIndex = 0u,
            .synthBold = (style == FontStyle::Bold || style == FontStyle::BoldItalic),
            .synthItalic = (style == FontStyle::Italic || style == FontStyle::BoldItalic)
        };
    }

    return ResolvedFace{};
}

bool TextEngine::EnsureFaceSize(FaceSlot& slot, keel::u16 sizeQ4) noexcept {
    if (!slot.face) return false;
    if (slot.currentSizeQ4 == sizeQ4) return true;
    // sizeQ4 is in quarter-pixels; FT_F26Dot6 is 1/64 px -> multiply by 16
    const FT_F26Dot6 charHeight = keel::as<FT_F26Dot6>(sizeQ4) * 16;
    if (FT_Set_Char_Size(AsFace(slot.face), 0, charHeight, 72, 72) != 0) {
        return false;
    }
    slot.currentSizeQ4 = sizeQ4;
    return true;
}

const TextEngine::GlyphEntry& TextEngine::ResolveGlyph(
    const ResolvedFace& rf,
    keel::u32 glyphIndex,
    keel::u16 sizeQ4,
    FontHinting hinting,
    bool subpixel,
    keel::u8 phase
) {
    const keel::u8 effPhase = UsesSubpixelPhase(hinting) ? keel::as<keel::u8>(phase & 0x03u) : 0u;
    const GlyphKey key{
        .glyphIndex = glyphIndex,
        .sizeQ4 = sizeQ4,
        .slotIndex = rf.slotIndex,
        .flags = PackGlyphFlags(hinting, subpixel, effPhase, rf.synthBold, rf.synthItalic)
    };

    if (const keel::u32* idxPtr = m_glyphMap.get(key)) {
        const keel::u32 idx = *idxPtr;
        MoveToFront(idx);
        return m_glyphNodes[idx].entry;
    }

    GlyphEntry entry{};
    entry.isSubpixel = subpixel;
    entry.empty = true;

    if (rf.slotIndex == detail::kSyntheticGlyphSlotIndex) {
        const keel::f32 fontSizePx = keel::as<keel::f32>(sizeQ4) * 0.25f;
        const keel::f32 phaseShiftPx = keel::as<keel::f32>(effPhase) * 0.25f;
        detail::RasterizeSyntheticGlyph(
            glyphIndex, fontSizePx, subpixel, phaseShiftPx, rf.synthBold, rf.synthItalic, entry
        );
    } else if (rf.slot && EnsureFaceSize(*rf.slot, sizeQ4)) {
        FT_Face face = AsFace(rf.slot->face);

        FT_Matrix mat{0x10000L, 0L, 0L, 0x10000L};
        if (rf.synthItalic) {
            mat.xy = keel::as<FT_Fixed>(0.18f * 65536.0f);
        }
        FT_Vector delta{keel::as<FT_Pos>(effPhase) * 16, 0};
        FT_Set_Transform(face, &mat, &delta);

        FT_Int32 loadFlags = FT_LOAD_DEFAULT;
        if (hinting == FontHinting::None) {
            loadFlags = FT_LOAD_NO_HINTING;
        } else if (hinting == FontHinting::Light) {
            loadFlags = FT_LOAD_TARGET_LIGHT;
        } else {
            loadFlags = subpixel ? FT_LOAD_TARGET_LCD : FT_LOAD_TARGET_NORMAL;
        }

        if (FT_Load_Glyph(face, glyphIndex, loadFlags) == 0) {
            FT_GlyphSlot gslot = face->glyph;
            if (rf.synthBold && gslot->format == FT_GLYPH_FORMAT_OUTLINE) {
                FT_GlyphSlot_Embolden(gslot);
            }

            // Record advance before rendering (unhinted linear advance for None/Light, hinted advance for Normal)
            if (UsesSubpixelPhase(hinting) && gslot->linearHoriAdvance > 0) {
                entry.advancePx = keel::as<keel::f32>(gslot->linearHoriAdvance) / 65536.0f;
            } else {
                entry.advancePx = keel::as<keel::f32>(gslot->advance.x) / 64.0f;
            }
            if (rf.synthBold) {
                entry.advancePx += 0.35f;
            }

            const FT_Render_Mode renderMode = subpixel ? FT_RENDER_MODE_LCD : FT_RENDER_MODE_NORMAL;
            if (FT_Render_Glyph(gslot, renderMode) == 0) {
                const FT_Bitmap& bm = gslot->bitmap;
                if (bm.buffer != nullptr && bm.width > 0u && bm.rows > 0u) {
                    const bool isLcdBm = (bm.pixel_mode == FT_PIXEL_MODE_LCD);
                    const keel::u32 pixelW = isLcdBm ? (bm.width / 3u) : bm.width;
                    const keel::u32 pixelH = bm.rows;
                    if (pixelW > 0u && pixelH > 0u) {
                        const keel::u32 rowBytes = isLcdBm ? (pixelW * 3u) : pixelW;
                        entry.width = keel::as<keel::u16>(pixelW);
                        entry.height = keel::as<keel::u16>(pixelH);
                        entry.strideBytes = keel::as<keel::u16>(rowBytes);
                        entry.bearingX = keel::as<keel::i16>(gslot->bitmap_left);
                        entry.bearingY = keel::as<keel::i16>(gslot->bitmap_top);
                        entry.isSubpixel = isLcdBm;
                        entry.empty = false;
                        entry.bitmap.resize(keel::as<keel::usize>(rowBytes) * keel::as<keel::usize>(pixelH));

                        const keel::i32 pitch = bm.pitch;
                        for (keel::u32 row = 0u; row < pixelH; ++row) {
                            const keel::u8* srcRow = (pitch >= 0)
                                ? (bm.buffer + keel::as<keel::usize>(row) * keel::as<keel::usize>(pitch))
                                : (bm.buffer + keel::as<keel::usize>(pixelH - 1u - row) * keel::as<keel::usize>(-pitch));
                            keel::mem_copy(
                                entry.bitmap.data() + keel::as<keel::usize>(row) * keel::as<keel::usize>(rowBytes),
                                srcRow,
                                rowBytes
                            );
                        }
                    }
                }
            }
        }
        FT_Set_Transform(face, nullptr, nullptr);
    }

    const keel::usize newBytes = entry.bitmap.capacity();
    while (!m_glyphMap.empty() &&
           (m_glyphMap.size() >= kMaxGlyphEntries ||
            (newBytes > 0u && m_totalGlyphBytes + newBytes > kMaxGlyphBytes))) {
        EvictTail();
    }

    keel::u32 slotIdx = kNil;
    if (m_freeHead != kNil) {
        slotIdx = m_freeHead;
        m_freeHead = m_glyphNodes[slotIdx].next;
        m_glyphNodes[slotIdx].key = key;
        m_glyphNodes[slotIdx].entry = keel::move(entry);
        m_glyphNodes[slotIdx].prev = kNil;
        m_glyphNodes[slotIdx].next = kNil;
    } else {
        if (m_glyphNodes.capacity() == 0u) {
            m_glyphNodes.reserve(512u);
        }
        slotIdx = keel::as<keel::u32>(m_glyphNodes.size());
        m_glyphNodes.push_back(GlyphNode{
            .key = key,
            .entry = keel::move(entry),
            .prev = kNil,
            .next = kNil
        });
    }

    m_totalGlyphBytes += newBytes;
    AttachFront(slotIdx);
    m_glyphMap.put(key, slotIdx);
    return m_glyphNodes[slotIdx].entry;
}

Vec2 TextEngine::MeasureText(
    keel::StringRef text,
    keel::f32 scaledFontSizePx,
    FontStyle style,
    FontHinting hinting
) {
    if (text.empty() || scaledFontSizePx <= 0.0f) {
        return {0.0f, 0.0f};
    }

    const ResolvedFace rf = ResolveFace(style);
    if (!rf.slot) {
        return {0.0f, 0.0f};
    }

    const keel::u16 sizeQ4 = QuantizeSizeQ4(scaledFontSizePx);
    if (!EnsureFaceSize(*rf.slot, sizeQ4)) {
        return {0.0f, 0.0f};
    }

    keel::u64 cacheHash = 0u;
    keel::usize cacheSlot = 0u;
    Vec2 cachedSize{};
    if (LookupMeasureCache(text, scaledFontSizePx, sizeQ4, style, hinting, cacheHash, cacheSlot, cachedSize)) {
        return cachedSize;
    }

    FT_Face face = AsFace(rf.slot->face);
    const bool subPhase = UsesSubpixelPhase(hinting);
    const FT_UInt kernMode = subPhase ? FT_KERNING_UNFITTED : FT_KERNING_DEFAULT;

    keel::f32 totalAdvance = 0.0f;
    keel::u32 prevGlyph = 0u;
    keel::u8 prevSlotIndex = 0xFFu;
    keel::usize offset = 0u;
    while (offset < text.size()) {
        const keel::u32 cp = keel::utf8_decode_next(text, offset);
        if (cp == '\n' || cp == '\r') continue;
        if (cp == '\t') {
            const keel::u32 spIdx = FT_Get_Char_Index(face, keel::as<keel::u32>(' '));
            const GlyphEntry& sp = ResolveGlyph(rf, spIdx, sizeQ4, hinting, false, 0u);
            totalAdvance += (sp.advancePx > 0.0f) ? (sp.advancePx * 4.0f) : (scaledFontSizePx * 2.4f);
            prevGlyph = 0u;
            prevSlotIndex = 0xFFu;
            continue;
        }
        ResolvedFace glyphFace{};
        keel::u32 glyphIdx = 0u;
        keel::discard(ResolveCodepointFace(cp, rf, glyphFace, glyphIdx));
        if (glyphFace.slotIndex == detail::kSyntheticGlyphSlotIndex) {
            totalAdvance += detail::MeasureSyntheticGlyphAdvancePx(
                glyphIdx, keel::as<keel::f32>(sizeQ4) * 0.25f, glyphFace.synthBold
            );
            prevGlyph = 0u;
            prevSlotIndex = detail::kSyntheticGlyphSlotIndex;
            continue;
        }
        keel::discard(EnsureFaceSize(*glyphFace.slot, sizeQ4));
        FT_Face activeFace = AsFace(glyphFace.slot->face);
        if (glyphFace.slotIndex == prevSlotIndex && FT_HAS_KERNING(activeFace) != 0 && prevGlyph != 0u && glyphIdx != 0u) {
            FT_Vector kern{};
            if (FT_Get_Kerning(activeFace, prevGlyph, glyphIdx, kernMode, &kern) == 0) {
                totalAdvance += keel::as<keel::f32>(kern.x) / 64.0f;
            }
        }
        const GlyphEntry& g = ResolveGlyph(glyphFace, glyphIdx, sizeQ4, hinting, false, 0u);
        totalAdvance += g.advancePx;
        prevGlyph = glyphIdx;
        prevSlotIndex = glyphFace.slotIndex;
    }

    const keel::f32 glyphBoxH = (face->units_per_EM > 0u && face->ascender > face->descender)
        ? (scaledFontSizePx * keel::as<keel::f32>(face->ascender - face->descender) / keel::as<keel::f32>(face->units_per_EM))
        : (scaledFontSizePx * 1.25f);
    const Vec2 result{totalAdvance, glyphBoxH};
    StoreMeasureCache(text, scaledFontSizePx, sizeQ4, style, hinting, cacheHash, cacheSlot, result);
    return result;
}

bool TextEngine::DrawText(
    keel::u32* dstBuffer,
    keel::u32 dstW,
    keel::u32 dstH,
    keel::u32 dstStride,
    keel::StringRef text,
    keel::f32 posX,
    keel::f32 posY,
    keel::f32 scaledFontSizePx,
    Color color,
    FontStyle style,
    Rect clipPx,
    const TextRenderSettings& settings,
    keel::f32 canvasScale
) {
    if (!dstBuffer || text.empty() || scaledFontSizePx <= 0.0f || color.a == 0u) {
        return true;
    }

    const ResolvedFace rf = ResolveFace(style);
    if (!rf.slot) {
        return false;
    }

    const keel::u16 sizeQ4 = QuantizeSizeQ4(scaledFontSizePx);
    if (!EnsureFaceSize(*rf.slot, sizeQ4)) {
        return false;
    }

    FT_Face face = AsFace(rf.slot->face);
    const keel::f32 ascPx = (face->units_per_EM > 0u && face->ascender > 0)
        ? (scaledFontSizePx * keel::as<keel::f32>(face->ascender) / keel::as<keel::f32>(face->units_per_EM))
        : (keel::as<keel::f32>(face->size->metrics.ascender) / 64.0f);
    const keel::i32 baselineY = keel::round_i32(posY + ascPx);

    const FontSmoothing effSmooth = TextCompositor::ResolveEffectiveSmoothing(settings.smoothing, canvasScale);
    const FontHinting effHint = TextCompositor::ResolveEffectiveHinting(settings.hinting, canvasScale);
    const bool useSubpixel = (effSmooth == FontSmoothing::SubpixelRGB || effSmooth == FontSmoothing::SubpixelBGR);
    const bool bgrOrder = (effSmooth == FontSmoothing::SubpixelBGR);
    const bool subPhase = UsesSubpixelPhase(effHint);
    const FT_UInt kernMode = subPhase ? FT_KERNING_UNFITTED : FT_KERNING_DEFAULT;

    keel::f32 penX = posX;
    keel::u32 prevGlyph = 0u;
    keel::u8 prevSlotIndex = 0xFFu;
    keel::usize offset = 0u;

    while (offset < text.size()) {
        const keel::u32 cp = keel::utf8_decode_next(text, offset);
        if (cp == '\n' || cp == '\r') continue;
        if (cp == '\t') {
            const keel::u32 spIdx = FT_Get_Char_Index(face, keel::as<keel::u32>(' '));
            const GlyphEntry& sp = ResolveGlyph(rf, spIdx, sizeQ4, effHint, false, 0u);
            penX += (sp.advancePx > 0.0f) ? (sp.advancePx * 4.0f) : (scaledFontSizePx * 2.4f);
            prevGlyph = 0u;
            prevSlotIndex = 0xFFu;
            continue;
        }

        ResolvedFace glyphFace{};
        keel::u32 glyphIdx = 0u;
        keel::discard(ResolveCodepointFace(cp, rf, glyphFace, glyphIdx));
        if (glyphFace.slotIndex != detail::kSyntheticGlyphSlotIndex) {
            keel::discard(EnsureFaceSize(*glyphFace.slot, sizeQ4));
            FT_Face activeFace = AsFace(glyphFace.slot->face);
            if (glyphFace.slotIndex == prevSlotIndex && FT_HAS_KERNING(activeFace) != 0 && prevGlyph != 0u && glyphIdx != 0u) {
                FT_Vector kern{};
                if (FT_Get_Kerning(activeFace, prevGlyph, glyphIdx, kernMode, &kern) == 0) {
                    penX += keel::as<keel::f32>(kern.x) / 64.0f;
                }
            }
        }

        keel::i32 cellX = 0;
        keel::u8 phase = 0u;
        if (subPhase) {
            // Quantize penX to nearest quarter-pixel [0, 0.25, 0.5, 0.75]
            const keel::i32 qx = keel::round_i32(penX * 4.0f);
            cellX = qx >> 2;
            phase = keel::as<keel::u8>(qx & 3);
        } else {
            cellX = keel::round_i32(penX);
        }

        const GlyphEntry& g = ResolveGlyph(glyphFace, glyphIdx, sizeQ4, effHint, useSubpixel, phase);
        if (!g.empty && !g.bitmap.empty()) {
            const keel::i32 gx = cellX + g.bearingX;
            const keel::i32 gy = baselineY - g.bearingY;
            if (g.isSubpixel) {
                TextCompositor::BlitSubpixelMask(
                    dstBuffer, dstW, dstH, dstStride,
                    g.bitmap.data(), g.width, g.height, g.strideBytes,
                    gx, gy, clipPx, color, settings, scaledFontSizePx, bgrOrder
                );
            } else {
                TextCompositor::BlitGrayscaleMask(
                    dstBuffer, dstW, dstH, dstStride,
                    g.bitmap.data(), g.width, g.height, g.strideBytes,
                    gx, gy, clipPx, color, settings, scaledFontSizePx
                );
            }
        }

        penX += g.advancePx;
        prevGlyph = glyphIdx;
        prevSlotIndex = glyphFace.slotIndex;
    }

    return true;
}

bool TextEngine::DrawTextBox(
    keel::u32* dstBuffer,
    keel::u32 dstW,
    keel::u32 dstH,
    keel::u32 dstStride,
    keel::StringRef text,
    Rect boundsPx,
    keel::f32 scaledFontSizePx,
    Color color,
    FontStyle style,
    keel::f32 alignX,
    keel::f32 alignY,
    Rect clipPx,
    const TextRenderSettings& settings,
    keel::f32 canvasScale
) {
    if (!dstBuffer || text.empty() || scaledFontSizePx <= 0.0f || color.a == 0u) {
        return true;
    }

    const ResolvedFace rf = ResolveFace(style);
    if (!rf.slot) {
        return false;
    }

    const keel::u16 sizeQ4 = QuantizeSizeQ4(scaledFontSizePx);
    if (!EnsureFaceSize(*rf.slot, sizeQ4)) {
        return false;
    }

    FT_Face face = AsFace(rf.slot->face);
    const keel::f32 ascPx = (face->units_per_EM > 0u && face->ascender > 0)
        ? (scaledFontSizePx * keel::as<keel::f32>(face->ascender) / keel::as<keel::f32>(face->units_per_EM))
        : (keel::as<keel::f32>(face->size->metrics.ascender) / 64.0f);

    // Measure cap-height ('H') for optically centered vertical placement inside buttons/inputs/tabs
    const FontHinting effHint = TextCompositor::ResolveEffectiveHinting(settings.hinting, canvasScale);
    const keel::u8 hintBits = keel::as<keel::u8>(effHint);
    keel::f32 capH = scaledFontSizePx * 0.72f;
    keel::f32 capBearingY = capH;
    if (rf.slot->capCacheValid && rf.slot->capCacheSizeQ4 == sizeQ4 && rf.slot->capCacheHinting == hintBits) {
        capH = rf.slot->capCacheHeightPx;
        capBearingY = rf.slot->capCacheBearingYPx;
    } else {
        const keel::u32 capIdx = FT_Get_Char_Index(face, keel::as<keel::u32>('H'));
        const GlyphEntry& capGlyph = ResolveGlyph(rf, capIdx, sizeQ4, effHint, false, 0u);
        capH = (!capGlyph.empty && capGlyph.height > 0u)
            ? keel::as<keel::f32>(capGlyph.height)
            : (scaledFontSizePx * 0.72f);
        capBearingY = (!capGlyph.empty && capGlyph.bearingY > 0)
            ? keel::as<keel::f32>(capGlyph.bearingY)
            : capH;
        rf.slot->capCacheSizeQ4 = sizeQ4;
        rf.slot->capCacheHinting = hintBits;
        rf.slot->capCacheHeightPx = capH;
        rf.slot->capCacheBearingYPx = capBearingY;
        rf.slot->capCacheValid = true;
    }

    const keel::f32 startX = (alignX > 0.0f)
        ? (boundsPx.x + (boundsPx.w - MeasureText(text, scaledFontSizePx, style, effHint).x) * alignX)
        : boundsPx.x;
    const keel::f32 baselineY = boundsPx.y + (boundsPx.h - capH) * alignY + capBearingY;
    const keel::f32 topY = baselineY - ascPx;

    return DrawText(
        dstBuffer, dstW, dstH, dstStride,
        text, startX, topY,
        scaledFontSizePx, color, style, clipPx, settings, canvasScale
    );
}

void TextEngine::TrimCaches() noexcept {
    m_glyphMap = {};
    m_glyphNodes = {};
    m_measureCache = {};
    for (auto& slot : m_faces) {
        slot.capCacheValid = false;
    }
    for (auto& slot : m_fallbackFaces) {
        slot.capCacheValid = false;
    }
    m_totalGlyphBytes = 0u;
    m_head = kNil;
    m_tail = kNil;
    m_freeHead = kNil;
}

void TextEngine::EvictTail() noexcept {
    if (m_tail == kNil) {
        return;
    }
    const keel::u32 slot = m_tail;
    GlyphNode& victim = m_glyphNodes[slot];
    const keel::usize oldBytes = victim.entry.bitmap.capacity();
    m_totalGlyphBytes = (m_totalGlyphBytes >= oldBytes) ? (m_totalGlyphBytes - oldBytes) : 0u;
    keel::discard(m_glyphMap.remove(victim.key));
    Detach(slot);
    victim.entry.bitmap = keel::Array<keel::u8>{};
    victim.next = m_freeHead;
    m_freeHead = slot;
}

void TextEngine::Detach(keel::u32 idx) noexcept {
    GlyphNode& n = m_glyphNodes[idx];
    if (n.prev != kNil) {
        m_glyphNodes[n.prev].next = n.next;
    } else {
        m_head = n.next;
    }
    if (n.next != kNil) {
        m_glyphNodes[n.next].prev = n.prev;
    } else {
        m_tail = n.prev;
    }
    n.prev = kNil;
    n.next = kNil;
}

void TextEngine::AttachFront(keel::u32 idx) noexcept {
    GlyphNode& n = m_glyphNodes[idx];
    n.prev = kNil;
    n.next = m_head;
    if (m_head != kNil) {
        m_glyphNodes[m_head].prev = idx;
    } else {
        m_tail = idx;
    }
    m_head = idx;
}

void TextEngine::MoveToFront(keel::u32 idx) noexcept {
    if (idx == m_head) {
        return;
    }
    Detach(idx);
    AttachFront(idx);
}

} // namespace guikit
