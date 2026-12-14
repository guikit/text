#pragma once

#include "guikit/backend/i_canvas.hpp"
#include "keel/core.h"
#include "synthetic_glyphs.hpp"

namespace guikit::detail {

struct RequestedFontWeight {
    bool bold{false};
    bool italic{false};
};

[[nodiscard]] constexpr keel::usize FontStyleSlotIndex(FontStyle style) noexcept {
    const keel::usize idx = keel::as<keel::usize>(style);
    return (idx < 5u) ? idx : 0u;
}

/// Derives the logical bold/italic intent of a resolved primary face so fallback faces
/// (user fallbacks, cross-style Monospace/Proportional, and procedural SDF glyphs) preserve
/// weight and slant even when the primary slot holds a genuine Bold/Italic TTF (`synth* == false`).
[[nodiscard]] constexpr RequestedFontWeight ExtractRequestedFontWeight(
    keel::u8 primarySlotIndex,
    bool primarySynthBold,
    bool primarySynthItalic
) noexcept {
    const keel::usize boldSlot = FontStyleSlotIndex(FontStyle::Bold);
    const keel::usize italicSlot = FontStyleSlotIndex(FontStyle::Italic);
    const keel::usize boldItalicSlot = FontStyleSlotIndex(FontStyle::BoldItalic);
    return RequestedFontWeight{
        .bold = primarySynthBold ||
                (primarySlotIndex == boldSlot) ||
                (primarySlotIndex == boldItalicSlot),
        .italic = primarySynthItalic ||
                  (primarySlotIndex == italicSlot) ||
                  (primarySlotIndex == boldItalicSlot)
    };
}

/// Shared 4-tier glyph fallback resolver used identically by both `keel::font` and FreeType backends:
/// 1. Primary resolved face
/// 2. User-registered fallback faces (`fallbackFaces`) in registration order
/// 3. Cross-style fallback (Proportional <-> Monospace, honoring bold/italic slots when available)
/// 4. Built-in procedural SDF synthetic glyph (`kSyntheticGlyphSlotIndex`)
template <
    typename FaceSlotT,
    typename FallbackArrayT,
    typename ResolvedFaceT,
    typename LookupGlyphFn
>
[[nodiscard]] inline bool ResolveCodepointWithFallback(
    keel::u32 codepoint,
    const ResolvedFaceT& primary,
    FaceSlotT* styleFaces,
    keel::usize styleFaceCount,
    FallbackArrayT& fallbackFaces,
    LookupGlyphFn&& lookupGlyph,
    ResolvedFaceT& outFace,
    keel::u32& outGlyphIndex
) noexcept {
    outFace = primary;
    outGlyphIndex = 0u;
    if (!primary.slot || !primary.slot->face) {
        return false;
    }

    const keel::u32 primaryIdx = lookupGlyph(*primary.slot, codepoint);
    if (primaryIdx != 0u) {
        outGlyphIndex = primaryIdx;
        return true;
    }

    const RequestedFontWeight want = ExtractRequestedFontWeight(
        primary.slotIndex, primary.synthBold, primary.synthItalic
    );

    // Tier 2: user-registered fallback faces
    for (keel::usize i = 0u; i < fallbackFaces.size(); ++i) {
        if (styleFaceCount + i >= keel::as<keel::usize>(kSyntheticGlyphSlotIndex)) {
            break;
        }
        FaceSlotT& fb = fallbackFaces[i];
        if (!fb.face) continue;
        const keel::u32 fbIdx = lookupGlyph(fb, codepoint);
        if (fbIdx != 0u) {
            outFace.slot = &fb;
            outFace.slotIndex = keel::as<keel::u8>(styleFaceCount + i);
            outFace.synthBold = want.bold;
            outFace.synthItalic = want.italic;
            outGlyphIndex = fbIdx;
            return true;
        }
    }

    // Tier 3: cross-style fallback (Proportional <-> Monospace) preserving weight & slant
    const keel::usize monoSlot = FontStyleSlotIndex(FontStyle::Monospace);
    if (primary.slotIndex == monoSlot) {
        struct CrossCandidate {
            keel::usize slotIdx;
            bool synthBold;
            bool synthItalic;
        };
        CrossCandidate candidates[4]{};
        keel::usize candCount = 0u;
        const keel::usize regSlot = FontStyleSlotIndex(FontStyle::Regular);
        const keel::usize boldSlot = FontStyleSlotIndex(FontStyle::Bold);
        const keel::usize italicSlot = FontStyleSlotIndex(FontStyle::Italic);
        const keel::usize boldItalicSlot = FontStyleSlotIndex(FontStyle::BoldItalic);

        if (want.bold && want.italic) {
            candidates[candCount++] = {boldItalicSlot, false, false};
            candidates[candCount++] = {boldSlot, false, true};
            candidates[candCount++] = {italicSlot, true, false};
            candidates[candCount++] = {regSlot, true, true};
        } else if (want.bold) {
            candidates[candCount++] = {boldSlot, false, false};
            candidates[candCount++] = {regSlot, true, false};
        } else if (want.italic) {
            candidates[candCount++] = {italicSlot, false, false};
            candidates[candCount++] = {regSlot, false, true};
        } else {
            candidates[candCount++] = {regSlot, false, false};
        }

        for (keel::usize ci = 0u; ci < candCount; ++ci) {
            const CrossCandidate& c = candidates[ci];
            if (c.slotIdx < styleFaceCount && styleFaces[c.slotIdx].face != nullptr) {
                const keel::u32 crossGlyph = lookupGlyph(styleFaces[c.slotIdx], codepoint);
                if (crossGlyph != 0u) {
                    outFace.slot = &styleFaces[c.slotIdx];
                    outFace.slotIndex = keel::as<keel::u8>(c.slotIdx);
                    outFace.synthBold = c.synthBold;
                    outFace.synthItalic = c.synthItalic;
                    outGlyphIndex = crossGlyph;
                    return true;
                }
            }
        }
    } else if (monoSlot < styleFaceCount && styleFaces[monoSlot].face != nullptr) {
        const keel::u32 crossGlyph = lookupGlyph(styleFaces[monoSlot], codepoint);
        if (crossGlyph != 0u) {
            outFace.slot = &styleFaces[monoSlot];
            outFace.slotIndex = keel::as<keel::u8>(monoSlot);
            outFace.synthBold = want.bold;
            outFace.synthItalic = want.italic;
            outGlyphIndex = crossGlyph;
            return true;
        }
    }

    // Tier 4: procedural SDF synthetic fallback glyph
    if (HasSyntheticGlyph(codepoint)) {
        outFace.slot = nullptr;
        outFace.slotIndex = kSyntheticGlyphSlotIndex;
        outFace.synthBold = want.bold;
        outFace.synthItalic = want.italic;
        outGlyphIndex = codepoint;
        return true;
    }

    return false;
}

} // namespace guikit::detail
