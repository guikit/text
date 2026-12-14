#pragma once

#include "guikit/backend/text_engine.hpp"
#include "keel/math.h"

namespace guikit::detail {

inline constexpr keel::u8 kSyntheticGlyphSlotIndex = 0xFEu;

/// Returns true if `codepoint` has a built-in procedural SDF vector fallback glyph
/// used when no loaded primary, user-fallback, or cross-style font face provides it.
[[nodiscard]] constexpr bool HasSyntheticGlyph(keel::u32 cp) noexcept {
    switch (cp) {
        // Corner, nesting, return, hook & keyboard arrows
        case 0x21A9u: // ↩
        case 0x21AAu: // ↪
        case 0x21B0u: // ↰
        case 0x21B1u: // ↱
        case 0x21B2u: // ↲
        case 0x21B3u: // ↳
        case 0x21B5u: // ↵
        case 0x21E7u: // ⇧
        case 0x232Bu: // ⌫
        case 0x23CEu: // ⏎
        // Cardinal & double arrows
        case 0x2190u: // ←
        case 0x2191u: // ↑
        case 0x2192u: // →
        case 0x2193u: // ↓
        case 0x2194u: // ↔
        case 0x2195u: // ↕
        case 0x21D0u: // ⇐
        case 0x21D2u: // ⇒
        case 0x21D4u: // ⇔
        // Triangles & disclosure pointers (large + small, filled + hollow)
        case 0x25B2u: // ▲
        case 0x25B3u: // △
        case 0x25B4u: // ▴
        case 0x25B5u: // ▵
        case 0x25B6u: // ▶
        case 0x25B7u: // ▷
        case 0x25B8u: // ▸
        case 0x25B9u: // ▹
        case 0x25BCu: // ▼
        case 0x25BDu: // ▽
        case 0x25BEu: // ▾
        case 0x25BFu: // ▿
        case 0x25C0u: // ◀
        case 0x25C1u: // ◁
        case 0x25C2u: // ◂
        case 0x25C3u: // ◃
        // Geometric markers & shapes
        case 0x25A0u: // ■
        case 0x25A1u: // □
        case 0x25AAu: // ▪
        case 0x25ABu: // ▫
        case 0x25C6u: // ◆
        case 0x25C7u: // ◇
        case 0x25CBu: // ○
        case 0x25CFu: // ●
        // Status, checks, crosses, stars & info/warning
        case 0x2139u: // ℹ
        case 0x2605u: // ★
        case 0x2606u: // ☆
        case 0x26A0u: // ⚠
        case 0x2713u: // ✓
        case 0x2714u: // ✔
        case 0x2715u: // ✕
        case 0x2716u: // ✖
        case 0x2717u: // ✗
        case 0x2718u: // ✘
        // Box-drawing tree connectors
        case 0x2500u: // ─
        case 0x2502u: // │
        case 0x250Cu: // ┌
        case 0x2510u: // ┐
        case 0x2514u: // └
        case 0x2518u: // ┘
        case 0x251Cu: // ├
        case 0x2524u: // ┤
        case 0x252Cu: // ┬
        case 0x2534u: // ┴
        case 0x253Cu: // ┼
            return true;
        default:
            return false;
    }
}

[[nodiscard]] constexpr keel::f32 SyntheticGlyphAdvanceEm(keel::u32 cp) noexcept {
    switch (cp) {
        case 0x25B4u: case 0x25B5u: case 0x25B8u: case 0x25B9u:
        case 0x25BEu: case 0x25BFu: case 0x25C2u: case 0x25C3u:
        case 0x25AAu: case 0x25ABu:
        case 0x2502u:
            return 0.56f;
        case 0x2191u: case 0x2193u: case 0x2195u:
            return 0.58f;
        case 0x21B0u: case 0x21B1u: case 0x21B2u: case 0x21B3u:
        case 0x21B5u: case 0x23CEu: case 0x21A9u: case 0x21AAu:
        case 0x21E7u:
            return 0.72f;
        case 0x2190u: case 0x2192u: case 0x2194u:
        case 0x21D0u: case 0x21D2u: case 0x21D4u:
        case 0x26A0u: case 0x2605u: case 0x2606u:
        case 0x232Bu:
            return 0.80f;
        case 0x2500u: case 0x250Cu: case 0x2510u: case 0x2514u: case 0x2518u:
        case 0x251Cu: case 0x2524u: case 0x252Cu: case 0x2534u: case 0x253Cu:
            return 0.62f;
        default:
            return 0.68f;
    }
}

[[nodiscard]] inline keel::f32 MeasureSyntheticGlyphAdvancePx(
    keel::u32 cp,
    keel::f32 fontSizePx,
    bool synthBold
) noexcept {
    keel::f32 adv = SyntheticGlyphAdvanceEm(cp) * fontSizePx;
    if (synthBold) {
        adv += 0.35f;
    }
    return adv;
}

namespace synth {

[[nodiscard]] inline keel::f32 SdSegment(
    keel::f32 px, keel::f32 py,
    keel::f32 ax, keel::f32 ay,
    keel::f32 bx, keel::f32 by
) noexcept {
    const keel::f32 pax = px - ax;
    const keel::f32 pay = py - ay;
    const keel::f32 bax = bx - ax;
    const keel::f32 bay = by - ay;
    const keel::f32 denom = bax * bax + bay * bay;
    const keel::f32 h = (denom > 1e-8f) ? keel::clamp((pax * bax + pay * bay) / denom, 0.0f, 1.0f) : 0.0f;
    const keel::f32 dx = pax - bax * h;
    const keel::f32 dy = pay - bay * h;
    return keel::sqrt(dx * dx + dy * dy);
}

[[nodiscard]] inline keel::f32 SdCircle(
    keel::f32 px, keel::f32 py,
    keel::f32 cx, keel::f32 cy,
    keel::f32 r
) noexcept {
    const keel::f32 dx = px - cx;
    const keel::f32 dy = py - cy;
    return keel::sqrt(dx * dx + dy * dy) - r;
}

[[nodiscard]] inline keel::f32 SdBox(
    keel::f32 px, keel::f32 py,
    keel::f32 cx, keel::f32 cy,
    keel::f32 hx, keel::f32 hy
) noexcept {
    const keel::f32 dx = keel::abs(px - cx) - hx;
    const keel::f32 dy = keel::abs(py - cy) - hy;
    const keel::f32 ox = keel::max(dx, 0.0f);
    const keel::f32 oy = keel::max(dy, 0.0f);
    return keel::sqrt(ox * ox + oy * oy) + keel::min(keel::max(dx, dy), 0.0f);
}

[[nodiscard]] inline keel::f32 SdTriangle(
    keel::f32 px, keel::f32 py,
    keel::f32 ax, keel::f32 ay,
    keel::f32 bx, keel::f32 by,
    keel::f32 cx, keel::f32 cy
) noexcept {
    const keel::f32 e0x = bx - ax, e0y = by - ay;
    const keel::f32 e1x = cx - bx, e1y = cy - by;
    const keel::f32 e2x = ax - cx, e2y = ay - cy;

    const keel::f32 v0x = px - ax, v0y = py - ay;
    const keel::f32 v1x = px - bx, v1y = py - by;
    const keel::f32 v2x = px - cx, v2y = py - cy;

    const keel::f32 d0 = SdSegment(px, py, ax, ay, bx, by);
    const keel::f32 d1 = SdSegment(px, py, bx, by, cx, cy);
    const keel::f32 d2 = SdSegment(px, py, cx, cy, ax, ay);
    const keel::f32 dist = keel::min(d0, keel::min(d1, d2));

    const keel::f32 s = (e0x * e2y - e0y * e2x >= 0.0f) ? -1.0f : 1.0f;
    const keel::f32 c0 = s * (v0x * e0y - v0y * e0x);
    const keel::f32 c1 = s * (v1x * e1y - v1y * e1x);
    const keel::f32 c2 = s * (v2x * e2y - v2y * e2x);
    const bool inside = (c0 <= 0.0f && c1 <= 0.0f && c2 <= 0.0f);
    return inside ? -dist : dist;
}

[[nodiscard]] inline keel::f32 SdStar5(
    keel::f32 px, keel::f32 py,
    keel::f32 cx, keel::f32 cy,
    keel::f32 rOuter,
    keel::f32 rInner
) noexcept {
    // 10 vertices alternating outer/inner starting at top (90 deg)
    static constexpr keel::f32 kCos[10] = {
         0.0000000f, -0.5877853f, -0.9510565f, -0.9510565f, -0.5877853f,
         0.0000000f,  0.5877853f,  0.9510565f,  0.9510565f,  0.5877853f
    };
    static constexpr keel::f32 kSin[10] = {
         1.0000000f,  0.8090170f,  0.3090170f, -0.3090170f, -0.8090170f,
        -1.0000000f, -0.8090170f, -0.3090170f,  0.3090170f,  0.8090170f
    };
    keel::f32 vx[10];
    keel::f32 vy[10];
    for (int i = 0; i < 10; ++i) {
        const keel::f32 r = ((i & 1) == 0) ? rOuter : rInner;
        vx[i] = cx + kCos[i] * r;
        vy[i] = cy + kSin[i] * r;
    }
    keel::f32 minD = 1e9f;
    bool inside = false;
    for (int i = 0, j = 9; i < 10; j = i++) {
        const keel::f32 d = SdSegment(px, py, vx[j], vy[j], vx[i], vy[i]);
        if (d < minD) minD = d;
        const bool cond = ((vy[i] > py) != (vy[j] > py)) &&
            (px < (vx[j] - vx[i]) * (py - vy[i]) / ((vy[j] - vy[i]) + 1e-12f) + vx[i]);
        if (cond) inside = !inside;
    }
    return inside ? -minD : minD;
}

/// Evaluates signed distance in em-space (negative = inside ink, positive = outside).
/// Coordinate space: `x` rightward from pen origin [0..advanceEm], `y` upward from baseline (cap-height ~0.72).
[[nodiscard]] inline keel::f32 EvalSyntheticGlyphSdf(
    keel::u32 cp,
    keel::f32 x,
    keel::f32 y,
    keel::f32 strokeHalfEm
) noexcept {
    const keel::f32 adv = SyntheticGlyphAdvanceEm(cp);
    const keel::f32 cx = adv * 0.5f;
    const keel::f32 cy = 0.35f; // optical vertical center of Latin/Cyrillic text
    const keel::f32 sw = strokeHalfEm;

    switch (cp) {
        case 0x21B3u: { // ↳ Downwards arrow with tip rightwards (nesting arrow)
            const keel::f32 x0 = 0.17f, x1 = 0.61f;
            const keel::f32 yTop = 0.67f, yMid = 0.23f;
            const keel::f32 h = 0.165f;
            keel::f32 d = SdSegment(x, y, x0, yTop, x0, yMid);
            d = keel::min(d, SdSegment(x, y, x0, yMid, x1, yMid));
            d = keel::min(d, SdSegment(x, y, x1 - h, yMid + h, x1, yMid));
            d = keel::min(d, SdSegment(x, y, x1 - h, yMid - h, x1, yMid));
            return d - sw;
        }
        case 0x21B2u: { // ↲ Downwards arrow with tip leftwards
            const keel::f32 x0 = adv - 0.17f, x1 = adv - 0.61f;
            const keel::f32 yTop = 0.67f, yMid = 0.23f;
            const keel::f32 h = 0.165f;
            keel::f32 d = SdSegment(x, y, x0, yTop, x0, yMid);
            d = keel::min(d, SdSegment(x, y, x0, yMid, x1, yMid));
            d = keel::min(d, SdSegment(x, y, x1 + h, yMid + h, x1, yMid));
            d = keel::min(d, SdSegment(x, y, x1 + h, yMid - h, x1, yMid));
            return d - sw;
        }
        case 0x21B1u: { // ↱ Upwards arrow with tip rightwards
            const keel::f32 x0 = 0.17f, x1 = 0.61f;
            const keel::f32 yBot = 0.06f, yTop = 0.50f;
            const keel::f32 h = 0.165f;
            keel::f32 d = SdSegment(x, y, x0, yBot, x0, yTop);
            d = keel::min(d, SdSegment(x, y, x0, yTop, x1, yTop));
            d = keel::min(d, SdSegment(x, y, x1 - h, yTop + h, x1, yTop));
            d = keel::min(d, SdSegment(x, y, x1 - h, yTop - h, x1, yTop));
            return d - sw;
        }
        case 0x21B0u: { // ↰ Upwards arrow with tip leftwards
            const keel::f32 x0 = adv - 0.17f, x1 = adv - 0.61f;
            const keel::f32 yBot = 0.06f, yTop = 0.50f;
            const keel::f32 h = 0.165f;
            keel::f32 d = SdSegment(x, y, x0, yBot, x0, yTop);
            d = keel::min(d, SdSegment(x, y, x0, yTop, x1, yTop));
            d = keel::min(d, SdSegment(x, y, x1 + h, yTop + h, x1, yTop));
            d = keel::min(d, SdSegment(x, y, x1 + h, yTop - h, x1, yTop));
            return d - sw;
        }
        case 0x21B5u:   // ↵
        case 0x23CEu: { // ⏎ Return arrow
            const keel::f32 x0 = 0.59f, x1 = 0.12f;
            const keel::f32 yTop = 0.66f, yMid = 0.24f;
            const keel::f32 h = 0.165f;
            keel::f32 d = SdSegment(x, y, x0, yTop, x0, yMid);
            d = keel::min(d, SdSegment(x, y, x0, yMid, x1, yMid));
            d = keel::min(d, SdSegment(x, y, x1 + h, yMid + h, x1, yMid));
            d = keel::min(d, SdSegment(x, y, x1 + h, yMid - h, x1, yMid));
            return d - sw;
        }
        case 0x21A9u: { // ↩ Leftwards arrow with hook
            const keel::f32 xL = 0.12f, xR = 0.50f;
            const keel::f32 yTop = 0.44f, yBot = 0.16f;
            const keel::f32 r = 0.14f;
            const keel::f32 h = 0.14f;
            keel::f32 d = SdSegment(x, y, xL, yTop, xR, yTop);
            d = keel::min(d, SdSegment(x, y, xL + h, yTop + h, xL, yTop));
            d = keel::min(d, SdSegment(x, y, xL + h, yTop - h, xL, yTop));
            d = keel::min(d, SdSegment(x, y, xR - 0.16f, yBot, xR, yBot));
            if (x >= xR) {
                d = keel::min(d, keel::abs(SdCircle(x, y, xR, (yTop + yBot) * 0.5f, r)));
            }
            return d - sw;
        }
        case 0x21AAu: { // ↪ Rightwards arrow with hook
            const keel::f32 mx = adv - x;
            return EvalSyntheticGlyphSdf(0x21A9u, mx, y, sw);
        }
        case 0x21E7u: { // ⇧ Upwards white arrow (Shift)
            const keel::f32 yTip = 0.68f, yHead = 0.34f, yBot = 0.05f;
            const keel::f32 hw = 0.27f, bw = 0.12f;
            keel::f32 d = SdSegment(x, y, cx, yTip, cx - hw, yHead);
            d = keel::min(d, SdSegment(x, y, cx, yTip, cx + hw, yHead));
            d = keel::min(d, SdSegment(x, y, cx - hw, yHead, cx - bw, yHead));
            d = keel::min(d, SdSegment(x, y, cx + bw, yHead, cx + hw, yHead));
            d = keel::min(d, SdSegment(x, y, cx - bw, yHead, cx - bw, yBot));
            d = keel::min(d, SdSegment(x, y, cx + bw, yHead, cx + bw, yBot));
            d = keel::min(d, SdSegment(x, y, cx - bw, yBot, cx + bw, yBot));
            return d - sw * 0.90f;
        }
        case 0x232Bu: { // ⌫ Backspace
            const keel::f32 xTip = 0.07f, xMid = 0.25f, xR = 0.73f;
            const keel::f32 yBot = 0.12f, yTop = 0.58f;
            keel::f32 d = SdSegment(x, y, xTip, cy, xMid, yTop);
            d = keel::min(d, SdSegment(x, y, xTip, cy, xMid, yBot));
            d = keel::min(d, SdSegment(x, y, xMid, yTop, xR, yTop));
            d = keel::min(d, SdSegment(x, y, xMid, yBot, xR, yBot));
            d = keel::min(d, SdSegment(x, y, xR, yBot, xR, yTop));
            const keel::f32 xc = 0.48f, xr = 0.11f;
            d = keel::min(d, SdSegment(x, y, xc - xr, cy - xr, xc + xr, cy + xr));
            d = keel::min(d, SdSegment(x, y, xc - xr, cy + xr, xc + xr, cy - xr));
            return d - sw * 0.85f;
        }
        case 0x2192u: { // →
            const keel::f32 x0 = 0.10f, x1 = adv - 0.10f, h = 0.18f;
            keel::f32 d = SdSegment(x, y, x0, cy, x1, cy);
            d = keel::min(d, SdSegment(x, y, x1 - h, cy + h, x1, cy));
            d = keel::min(d, SdSegment(x, y, x1 - h, cy - h, x1, cy));
            return d - sw;
        }
        case 0x2190u: { // ←
            return EvalSyntheticGlyphSdf(0x2192u, adv - x, y, sw);
        }
        case 0x2191u: { // ↑
            const keel::f32 y0 = 0.06f, y1 = 0.66f, h = 0.17f;
            keel::f32 d = SdSegment(x, y, cx, y0, cx, y1);
            d = keel::min(d, SdSegment(x, y, cx - h, y1 - h, cx, y1));
            d = keel::min(d, SdSegment(x, y, cx + h, y1 - h, cx, y1));
            return d - sw;
        }
        case 0x2193u: { // ↓
            const keel::f32 y0 = 0.66f, y1 = 0.06f, h = 0.17f;
            keel::f32 d = SdSegment(x, y, cx, y0, cx, y1);
            d = keel::min(d, SdSegment(x, y, cx - h, y1 + h, cx, y1));
            d = keel::min(d, SdSegment(x, y, cx + h, y1 + h, cx, y1));
            return d - sw;
        }
        case 0x2194u: { // ↔
            const keel::f32 x0 = 0.09f, x1 = adv - 0.09f, h = 0.16f;
            keel::f32 d = SdSegment(x, y, x0, cy, x1, cy);
            d = keel::min(d, SdSegment(x, y, x0 + h, cy + h, x0, cy));
            d = keel::min(d, SdSegment(x, y, x0 + h, cy - h, x0, cy));
            d = keel::min(d, SdSegment(x, y, x1 - h, cy + h, x1, cy));
            d = keel::min(d, SdSegment(x, y, x1 - h, cy - h, x1, cy));
            return d - sw;
        }
        case 0x2195u: { // ↕
            const keel::f32 y0 = 0.05f, y1 = 0.67f, h = 0.15f;
            keel::f32 d = SdSegment(x, y, cx, y0, cx, y1);
            d = keel::min(d, SdSegment(x, y, cx - h, y0 + h, cx, y0));
            d = keel::min(d, SdSegment(x, y, cx + h, y0 + h, cx, y0));
            d = keel::min(d, SdSegment(x, y, cx - h, y1 - h, cx, y1));
            d = keel::min(d, SdSegment(x, y, cx + h, y1 - h, cx, y1));
            return d - sw;
        }
        case 0x21D2u: { // ⇒
            const keel::f32 x0 = 0.09f, x1 = adv - 0.09f, h = 0.20f, off = 0.085f;
            keel::f32 d = SdSegment(x, y, x0, cy + off, x1 - h * 0.55f, cy + off);
            d = keel::min(d, SdSegment(x, y, x0, cy - off, x1 - h * 0.55f, cy - off));
            d = keel::min(d, SdSegment(x, y, x1 - h, cy + h, x1, cy));
            d = keel::min(d, SdSegment(x, y, x1 - h, cy - h, x1, cy));
            return d - sw * 0.90f;
        }
        case 0x21D0u: { // ⇐
            return EvalSyntheticGlyphSdf(0x21D2u, adv - x, y, sw);
        }
        case 0x21D4u: { // ⇔
            const keel::f32 x0 = 0.08f, x1 = adv - 0.08f, h = 0.18f, off = 0.08f;
            keel::f32 d = SdSegment(x, y, x0 + h * 0.55f, cy + off, x1 - h * 0.55f, cy + off);
            d = keel::min(d, SdSegment(x, y, x0 + h * 0.55f, cy - off, x1 - h * 0.55f, cy - off));
            d = keel::min(d, SdSegment(x, y, x0 + h, cy + h, x0, cy));
            d = keel::min(d, SdSegment(x, y, x0 + h, cy - h, x0, cy));
            d = keel::min(d, SdSegment(x, y, x1 - h, cy + h, x1, cy));
            d = keel::min(d, SdSegment(x, y, x1 - h, cy - h, x1, cy));
            return d - sw * 0.88f;
        }

        // Filled & hollow triangles
        case 0x25B6u: case 0x25B7u: case 0x25B8u: case 0x25B9u: { // ▶ ▷ ▸ ▹
            const bool smallTri = (cp == 0x25B8u || cp == 0x25B9u);
            const bool hollow = (cp == 0x25B7u || cp == 0x25B9u);
            const keel::f32 rx = smallTri ? 0.17f : 0.24f;
            const keel::f32 ry = smallTri ? 0.19f : 0.26f;
            const keel::f32 d = SdTriangle(x, y, cx - rx, cy + ry, cx - rx, cy - ry, cx + rx, cy);
            return hollow ? (keel::abs(d) - sw * 0.92f) : d;
        }
        case 0x25C0u: case 0x25C1u: case 0x25C2u: case 0x25C3u: { // ◀ ◁ ◂ ◃
            const bool smallTri = (cp == 0x25C2u || cp == 0x25C3u);
            const bool hollow = (cp == 0x25C1u || cp == 0x25C3u);
            const keel::f32 rx = smallTri ? 0.17f : 0.24f;
            const keel::f32 ry = smallTri ? 0.19f : 0.26f;
            const keel::f32 d = SdTriangle(x, y, cx + rx, cy + ry, cx - rx, cy, cx + rx, cy - ry);
            return hollow ? (keel::abs(d) - sw * 0.92f) : d;
        }
        case 0x25B2u: case 0x25B3u: case 0x25B4u: case 0x25B5u: { // ▲ △ ▴ ▵
            const bool smallTri = (cp == 0x25B4u || cp == 0x25B5u);
            const bool hollow = (cp == 0x25B3u || cp == 0x25B5u);
            const keel::f32 rx = smallTri ? 0.19f : 0.26f;
            const keel::f32 ry = smallTri ? 0.17f : 0.24f;
            const keel::f32 d = SdTriangle(x, y, cx, cy + ry, cx - rx, cy - ry, cx + rx, cy - ry);
            return hollow ? (keel::abs(d) - sw * 0.92f) : d;
        }
        case 0x25BCu: case 0x25BDu: case 0x25BEu: case 0x25BFu: { // ▼ ▽ ▾ ▿
            const bool smallTri = (cp == 0x25BEu || cp == 0x25BFu);
            const bool hollow = (cp == 0x25BDu || cp == 0x25BFu);
            const keel::f32 rx = smallTri ? 0.19f : 0.26f;
            const keel::f32 ry = smallTri ? 0.17f : 0.24f;
            const keel::f32 d = SdTriangle(x, y, cx - rx, cy + ry, cx, cy - ry, cx + rx, cy + ry);
            return hollow ? (keel::abs(d) - sw * 0.92f) : d;
        }

        // Geometric shapes
        case 0x25CFu: return SdCircle(x, y, cx, cy, 0.23f);                             // ●
        case 0x25CBu: return keel::abs(SdCircle(x, y, cx, cy, 0.23f)) - sw * 0.95f;     // ○
        case 0x25A0u: return SdBox(x, y, cx, cy, 0.23f, 0.23f);                         // ■
        case 0x25A1u: return keel::abs(SdBox(x, y, cx, cy, 0.23f, 0.23f)) - sw * 0.95f; // □
        case 0x25AAu: return SdBox(x, y, cx, cy, 0.14f, 0.14f);                         // ▪
        case 0x25ABu: return keel::abs(SdBox(x, y, cx, cy, 0.14f, 0.14f)) - sw * 0.90f; // ▫
        case 0x25C6u:
        case 0x25C7u: { // ◆ ◇
            const keel::f32 r = 0.26f;
            const keel::f32 d = (keel::abs(x - cx) + keel::abs(y - cy) - r) * 0.70710678f;
            return (cp == 0x25C7u) ? (keel::abs(d) - sw * 0.95f) : d;
        }

        // Checks, crosses, stars, warning, info
        case 0x2713u:
        case 0x2714u: { // ✓ ✔
            const keel::f32 wMul = (cp == 0x2714u) ? 1.45f : 1.0f;
            keel::f32 d = SdSegment(x, y, 0.11f, 0.33f, 0.28f, 0.13f);
            d = keel::min(d, SdSegment(x, y, 0.28f, 0.13f, 0.60f, 0.60f));
            return d - sw * wMul;
        }
        case 0x2715u: case 0x2716u: case 0x2717u: case 0x2718u: { // ✕ ✖ ✗ ✘
            const bool heavy = (cp == 0x2716u || cp == 0x2718u);
            const keel::f32 wMul = heavy ? 1.45f : 1.0f;
            const keel::f32 r = 0.21f;
            keel::f32 d = SdSegment(x, y, cx - r, cy - r, cx + r, cy + r);
            d = keel::min(d, SdSegment(x, y, cx - r, cy + r, cx + r, cy - r));
            return d - sw * wMul;
        }
        case 0x2605u: return SdStar5(x, y, cx, cy + 0.02f, 0.32f, 0.13f);                         // ★
        case 0x2606u: return keel::abs(SdStar5(x, y, cx, cy + 0.02f, 0.32f, 0.13f)) - sw * 0.85f; // ☆
        case 0x26A0u: { // ⚠
            const keel::f32 tri = keel::abs(SdTriangle(x, y, cx, 0.68f, 0.09f, 0.06f, adv - 0.09f, 0.06f)) - sw * 0.92f;
            const keel::f32 bar = SdSegment(x, y, cx, 0.48f, cx, 0.28f) - sw * 0.95f;
            const keel::f32 dot = SdCircle(x, y, cx, 0.17f, sw * 1.15f);
            return keel::min(tri, keel::min(bar, dot));
        }
        case 0x2139u: { // ℹ
            const keel::f32 ring = keel::abs(SdCircle(x, y, cx, cy, 0.28f)) - sw * 0.85f;
            const keel::f32 stem = SdSegment(x, y, cx, cy - 0.13f, cx, cy + 0.03f) - sw * 1.05f;
            const keel::f32 dot = SdCircle(x, y, cx, cy + 0.13f, sw * 1.10f);
            return keel::min(ring, keel::min(stem, dot));
        }

        // Box-drawing tree connectors
        case 0x2500u: return SdSegment(x, y, 0.0f, cy, adv, cy) - sw * 0.90f;     // ─
        case 0x2502u: return SdSegment(x, y, cx, -0.18f, cx, 0.86f) - sw * 0.90f; // │
        case 0x250Cu: { // ┌
            keel::f32 d = SdSegment(x, y, cx, cy, adv, cy);
            d = keel::min(d, SdSegment(x, y, cx, cy, cx, -0.18f));
            return d - sw * 0.90f;
        }
        case 0x2510u: { // ┐
            keel::f32 d = SdSegment(x, y, 0.0f, cy, cx, cy);
            d = keel::min(d, SdSegment(x, y, cx, cy, cx, -0.18f));
            return d - sw * 0.90f;
        }
        case 0x2514u: { // └
            keel::f32 d = SdSegment(x, y, cx, 0.86f, cx, cy);
            d = keel::min(d, SdSegment(x, y, cx, cy, adv, cy));
            return d - sw * 0.90f;
        }
        case 0x2518u: { // ┘
            keel::f32 d = SdSegment(x, y, cx, 0.86f, cx, cy);
            d = keel::min(d, SdSegment(x, y, 0.0f, cy, cx, cy));
            return d - sw * 0.90f;
        }
        case 0x251Cu: { // ├
            keel::f32 d = SdSegment(x, y, cx, -0.18f, cx, 0.86f);
            d = keel::min(d, SdSegment(x, y, cx, cy, adv, cy));
            return d - sw * 0.90f;
        }
        case 0x2524u: { // ┤
            keel::f32 d = SdSegment(x, y, cx, -0.18f, cx, 0.86f);
            d = keel::min(d, SdSegment(x, y, 0.0f, cy, cx, cy));
            return d - sw * 0.90f;
        }
        case 0x252Cu: { // ┬
            keel::f32 d = SdSegment(x, y, 0.0f, cy, adv, cy);
            d = keel::min(d, SdSegment(x, y, cx, cy, cx, -0.18f));
            return d - sw * 0.90f;
        }
        case 0x2534u: { // ┴
            keel::f32 d = SdSegment(x, y, 0.0f, cy, adv, cy);
            d = keel::min(d, SdSegment(x, y, cx, 0.86f, cx, cy));
            return d - sw * 0.90f;
        }
        case 0x253Cu: { // ┼
            keel::f32 d = SdSegment(x, y, 0.0f, cy, adv, cy);
            d = keel::min(d, SdSegment(x, y, cx, -0.18f, cx, 0.86f));
            return d - sw * 0.90f;
        }
        default:
            return 1.0f;
    }
}

[[nodiscard]] inline keel::f32 SampleCoverage4x4(
    keel::u32 cp,
    keel::f32 pxCenterX,
    keel::f32 pxCenterYUp,
    keel::f32 invEm,
    keel::f32 strokeHalfEm,
    bool synthItalic
) noexcept {
    static constexpr keel::f32 kOffsets[4] = {-0.375f, -0.125f, 0.125f, 0.375f};
    keel::f32 cov = 0.0f;
    for (int sy = 0; sy < 4; ++sy) {
        const keel::f32 gy = (pxCenterYUp + kOffsets[sy]) * invEm;
        for (int sx = 0; sx < 4; ++sx) {
            keel::f32 gx = (pxCenterX + kOffsets[sx]) * invEm;
            if (synthItalic) {
                gx -= 0.18f * gy;
            }
            if (EvalSyntheticGlyphSdf(cp, gx, gy, strokeHalfEm) <= 0.0f) {
                cov += 1.0f;
            }
        }
    }
    return cov * (1.0f / 16.0f);
}

[[nodiscard]] inline keel::f32 SampleSubpixelColumn(
    keel::u32 cp,
    keel::f32 subCenterX,
    keel::f32 pxCenterYUp,
    keel::f32 invEm,
    keel::f32 strokeHalfEm,
    bool synthItalic
) noexcept {
    static constexpr keel::f32 kYOffsets[4] = {-0.375f, -0.125f, 0.125f, 0.375f};
    static constexpr keel::f32 kXOffsets[2] = {-0.0833333f, 0.0833333f};
    keel::f32 cov = 0.0f;
    for (int sy = 0; sy < 4; ++sy) {
        const keel::f32 gy = (pxCenterYUp + kYOffsets[sy]) * invEm;
        for (int sx = 0; sx < 2; ++sx) {
            keel::f32 gx = (subCenterX + kXOffsets[sx]) * invEm;
            if (synthItalic) {
                gx -= 0.18f * gy;
            }
            if (EvalSyntheticGlyphSdf(cp, gx, gy, strokeHalfEm) <= 0.0f) {
                cov += 1.0f;
            }
        }
    }
    return cov * (1.0f / 8.0f);
}

} // namespace synth

/// Rasterizes a procedural SDF vector glyph into a `GlyphEntry`-compatible output struct.
template <typename GlyphEntryT>
inline void RasterizeSyntheticGlyph(
    keel::u32 cp,
    keel::f32 fontSizePx,
    bool subpixel,
    keel::f32 phaseShiftPx,
    bool synthBold,
    bool synthItalic,
    GlyphEntryT& outEntry
) {
    outEntry.isSubpixel = subpixel;
    outEntry.empty = true;
    outEntry.advancePx = MeasureSyntheticGlyphAdvancePx(cp, fontSizePx, synthBold);

    if (fontSizePx <= 0.5f || !HasSyntheticGlyph(cp)) {
        return;
    }

    const keel::f32 invEm = 1.0f / fontSizePx;
    // Crisp minimum half-stroke width so thin stems never vanish at 10-14px
    keel::f32 strokeHalfPx = keel::max(0.56f, fontSizePx * 0.044f);
    if (synthBold) {
        strokeHalfPx *= 1.24f;
    }
    const keel::f32 strokeHalfEm = strokeHalfPx * invEm;

    const keel::f32 advPx = SyntheticGlyphAdvanceEm(cp) * fontSizePx;
    const keel::f32 italicPad = synthItalic ? (fontSizePx * 0.18f) : 0.0f;
    const keel::i32 minX = keel::as<keel::i32>(keel::floor(-0.08f * fontSizePx - 1.0f + phaseShiftPx));
    const keel::i32 maxX = keel::as<keel::i32>(keel::ceil(advPx + 0.08f * fontSizePx + italicPad + 2.0f + phaseShiftPx));
    const keel::i32 minYUp = keel::as<keel::i32>(keel::floor(-0.22f * fontSizePx - 1.0f));
    const keel::i32 maxYUp = keel::as<keel::i32>(keel::ceil(0.92f * fontSizePx + 1.0f));

    const keel::i32 w = maxX - minX;
    const keel::i32 h = maxYUp - minYUp;
    if (w <= 0 || h <= 0 || w > 512 || h > 512) {
        return;
    }

    const keel::u32 pixelW = keel::as<keel::u32>(w);
    const keel::u32 pixelH = keel::as<keel::u32>(h);
    const keel::u32 rowBytes = subpixel ? (pixelW * 3u) : pixelW;

    keel::Array<keel::u8> raw;
    raw.resize(keel::as<keel::usize>(rowBytes) * keel::as<keel::usize>(pixelH), 0u);

    keel::u32 trimLeft = pixelW;
    keel::u32 trimRight = 0u;
    keel::u32 trimTop = pixelH;
    keel::u32 trimBottom = 0u;

    if (subpixel) {
        const keel::usize subCount = keel::as<keel::usize>(pixelW) * 3u + 2u;
        keel::Array<keel::f32> subRow;
        subRow.resize(subCount, 0.0f);

        for (keel::u32 row = 0u; row < pixelH; ++row) {
            const keel::f32 yUp = keel::as<keel::f32>(maxYUp - 1 - keel::as<keel::i32>(row)) + 0.5f;
            for (keel::usize s = 0u; s < subCount; ++s) {
                // s = 1 aligns with subpixel 0 (left third of pixel 0)
                const keel::f32 subX = keel::as<keel::f32>(minX) + (keel::as<keel::f32>(s) - 0.5f) * (1.0f / 3.0f) - phaseShiftPx;
                subRow[s] = synth::SampleSubpixelColumn(cp, subX, yUp, invEm, strokeHalfEm, synthItalic);
            }
            keel::u8* dstRow = raw.data() + keel::as<keel::usize>(row) * keel::as<keel::usize>(rowBytes);
            for (keel::u32 col = 0u; col < pixelW; ++col) {
                keel::u8 maxChan = 0u;
                for (keel::u32 c = 0u; c < 3u; ++c) {
                    const keel::usize si = keel::as<keel::usize>(col) * 3u + c + 1u;
                    // Balanced 3-tap LCD filter [2/9, 5/9, 2/9] to suppress color fringes
                    const keel::f32 filtered =
                        subRow[si - 1u] * (2.0f / 9.0f) +
                        subRow[si]      * (5.0f / 9.0f) +
                        subRow[si + 1u] * (2.0f / 9.0f);
                    const keel::u8 v = keel::as<keel::u8>(keel::clamp(keel::round_i32(filtered * 255.0f), 0, 255));
                    dstRow[col * 3u + c] = v;
                    if (v > maxChan) maxChan = v;
                }
                if (maxChan > 0u) {
                    if (col < trimLeft) trimLeft = col;
                    if (col + 1u > trimRight) trimRight = col + 1u;
                    if (row < trimTop) trimTop = row;
                    if (row + 1u > trimBottom) trimBottom = row + 1u;
                }
            }
        }
    } else {
        for (keel::u32 row = 0u; row < pixelH; ++row) {
            const keel::f32 yUp = keel::as<keel::f32>(maxYUp - 1 - keel::as<keel::i32>(row)) + 0.5f;
            keel::u8* dstRow = raw.data() + keel::as<keel::usize>(row) * keel::as<keel::usize>(rowBytes);
            for (keel::u32 col = 0u; col < pixelW; ++col) {
                const keel::f32 xPx = keel::as<keel::f32>(minX + keel::as<keel::i32>(col)) + 0.5f - phaseShiftPx;
                const keel::f32 cov = synth::SampleCoverage4x4(cp, xPx, yUp, invEm, strokeHalfEm, synthItalic);
                const keel::u8 v = keel::as<keel::u8>(keel::clamp(keel::round_i32(cov * 255.0f), 0, 255));
                dstRow[col] = v;
                if (v > 0u) {
                    if (col < trimLeft) trimLeft = col;
                    if (col + 1u > trimRight) trimRight = col + 1u;
                    if (row < trimTop) trimTop = row;
                    if (row + 1u > trimBottom) trimBottom = row + 1u;
                }
            }
        }
    }

    if (trimLeft >= trimRight || trimTop >= trimBottom) {
        return;
    }

    const keel::u32 finalW = trimRight - trimLeft;
    const keel::u32 finalH = trimBottom - trimTop;
    const keel::u32 bpp = subpixel ? 3u : 1u;
    const keel::u32 finalStride = finalW * bpp;

    outEntry.bitmap.resize(keel::as<keel::usize>(finalStride) * keel::as<keel::usize>(finalH));
    for (keel::u32 r = 0u; r < finalH; ++r) {
        const keel::u8* src = raw.data() +
            keel::as<keel::usize>(trimTop + r) * keel::as<keel::usize>(rowBytes) +
            keel::as<keel::usize>(trimLeft) * keel::as<keel::usize>(bpp);
        keel::u8* dst = outEntry.bitmap.data() + keel::as<keel::usize>(r) * keel::as<keel::usize>(finalStride);
        keel::mem_copy(dst, src, finalStride);
    }

    outEntry.width = keel::as<keel::u16>(finalW);
    outEntry.height = keel::as<keel::u16>(finalH);
    outEntry.strideBytes = keel::as<keel::u16>(finalStride);
    outEntry.bearingX = keel::as<keel::i16>(minX + keel::as<keel::i32>(trimLeft));
    outEntry.bearingY = keel::as<keel::i16>(maxYUp - keel::as<keel::i32>(trimTop));
    outEntry.isSubpixel = subpixel;
    outEntry.empty = false;
}

} // namespace guikit::detail
