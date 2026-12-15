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
} // namespace

MaterialPlan classify(const DrawState& state, unsigned count) {
    const auto& s = state.stages;
    const auto mode = state.surface;
    const bool tinted = mode == SurfaceMode::TintedReflection;
    const bool reflection = tinted || mode == SurfaceMode::Reflection;
    for (unsigned i = 0; i < count; ++i) {
        DWORD result = reflection && i == 1 ? D3DTA_TEMP : D3DTA_CURRENT;
        if (s[i][D3DTSS_RESULTARG] != result) return {};
    }
    if (mode != SurfaceMode::None)
        return {Program::Surface, tinted ? Factor : 0, 0, tinted ? SurfaceMode::Reflection : mode};

    if (count > 2) return {};
    int rgb = Diffuse, alpha = Diffuse;
    for (unsigned i = 0; i < count; ++i) {
        rgb = product(s[i], i, false, rgb);
        alpha = product(s[i], i, true, alpha);
        if (rgb == Invalid || alpha == Invalid) return {};
    }
    return {Program::Modulate, rgb, alpha};
}
} // namespace Matrix::Render
