// MatrixGame - SR2 Planetary battles engine
// Licensed under GPLv2 or any later version; see LICENSE.
#include "Material.hpp"

namespace Matrix::Render {
namespace {
// Most terrain, user interface and particle passes consist of a product
// of at most three terms. Fold only operations where no intermediate
// clamp or temporary register can change the result.
int product(const Stage& stage, unsigned index, bool alpha, int previous) {
    auto term = [&](DWORD arg) -> int {
        switch (arg) {
            case D3DTA_CURRENT: return previous;
            case D3DTA_DIFFUSE: return Diffuse;
            case D3DTA_TEXTURE: return index == 0 ? TextureSample : Invalid;
            case D3DTA_TFACTOR: return Factor;
            default: return Invalid;
        }
    };
    auto op = alpha ? D3DTSS_ALPHAOP : D3DTSS_COLOROP;
    switch (stage[op]) {
        case D3DTOP_DISABLE: return previous;
        case D3DTOP_SELECTARG1: return term(stage[op + 1]);
        case D3DTOP_SELECTARG2: return term(stage[op + 2]);
        case D3DTOP_MODULATE: {
            int a = term(stage[op + 1]), b = term(stage[op + 2]);
            return (a & b) ? Invalid : (a | b);
        }
        default: return Invalid;
    }
}

bool selects(const Stage& stage, DWORD source, bool alpha = false) {
    auto op = alpha ? D3DTSS_ALPHAOP : D3DTSS_COLOROP;
    if (stage[op] == D3DTOP_SELECTARG1) return stage[op + 1] == source;
    if (stage[op] == D3DTOP_SELECTARG2) return stage[op + 2] == source;
    return alpha && stage[op] == D3DTOP_DISABLE && source == D3DTA_CURRENT;
}

bool color(const Stage& stage, DWORD op, DWORD a, DWORD b) {
    return stage[D3DTSS_COLOROP] == op && stage[D3DTSS_COLORARG1] == a && stage[D3DTSS_COLORARG2] == b;
}

bool combines(const Stage& stage, DWORD op, DWORD a, DWORD b) {
    return color(stage, op, a, b) || color(stage, op, b, a);
}

bool water(const Stage& base, const Stage& reflection) {
    return combines(base, D3DTOP_MODULATE2X, D3DTA_TEXTURE, D3DTA_DIFFUSE) &&
           selects(base, D3DTA_CURRENT, true) &&
           color(reflection, D3DTOP_BLENDTEXTUREALPHA, D3DTA_TEXTURE, D3DTA_CURRENT) &&
           selects(reflection, D3DTA_CURRENT, true);
}

bool mask(const Stage& stage) {
    return selects(stage, D3DTA_CURRENT) && selects(stage, D3DTA_TEXTURE, true);
}

bool reflective(const std::array<Stage, MaxStages>& s, unsigned n) {
    return selects(s[0], D3DTA_TEXTURE) &&
           combines(s[1], D3DTOP_MODULATE, D3DTA_TEXTURE, D3DTA_CURRENT) &&
           combines(s[2], D3DTOP_MODULATE, D3DTA_TEXTURE, D3DTA_DIFFUSE) &&
           selects(s[2], D3DTA_TEXTURE, true) &&
           (n == 4 || (combines(s[3], D3DTOP_MODULATE, D3DTA_TFACTOR, D3DTA_CURRENT) &&
                       selects(s[3], D3DTA_CURRENT, true))) &&
           combines(s[n - 1], D3DTOP_ADD, D3DTA_TEMP, D3DTA_CURRENT) && selects(s[n - 1], D3DTA_CURRENT, true);
}
} // namespace

MaterialPlan classify(const std::array<Stage, MaxStages>& s, unsigned count) {
    if (count > 5) return {};
    const bool reflection = count >= 4;
    for (unsigned i = 0; i < count; ++i) {
        DWORD result = reflection && i == 1 ? D3DTA_TEMP : D3DTA_CURRENT;
        if (s[i][D3DTSS_RESULTARG] != result) return {};
    }
    if (reflection) {
        if (!reflective(s, count)) return {};
        return {Program::Surface, count == 5 ? Factor : 0, 0, SurfaceMode::Reflection};
    }
    if (count == 3) {
        if (mask(s[0]) && water(s[1], s[2])) return {Program::Surface, 0, 0, SurfaceMode::Shore};
        return {};
    }
    if (count == 2) {
        if (water(s[0], s[1])) return {Program::Surface, 0, 0, SurfaceMode::Water};
        if (mask(s[0]) && selects(s[1], D3DTA_TEXTURE) && selects(s[1], D3DTA_CURRENT, true))
            return {Program::Surface, 0, 0, SurfaceMode::Mask};
    }
    int rgb = Diffuse, alpha = Diffuse;
    for (unsigned i = 0; i < count; ++i) {
        rgb = product(s[i], i, false, rgb);
        alpha = product(s[i], i, true, alpha);
        if (rgb == Invalid || alpha == Invalid) return {};
    }
    return {Program::Modulate, rgb, alpha};
}
} // namespace Matrix::Render
