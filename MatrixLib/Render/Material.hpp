// MatrixGame - SR2 Planetary battles engine
// Licensed under GPLv2 or any later version; see LICENSE.
#pragma once

#include "Draw.hpp"
#include "TextureStages.hpp"

namespace Matrix::Render {
constexpr unsigned MaxTextures = 6;
enum class Program { Combiner, Modulate, Surface, Count };

struct MaterialPlan {
    Program program = Program::Combiner;
    int rgb{}, alpha{};
    SurfaceMode surface{};

    unsigned slots() const {
        return program == Program::Modulate ? 1 : program == Program::Surface ? 3 : MaxTextures;
    }
    bool samples(unsigned slot, unsigned stages) const {
        if (program == Program::Modulate) return (rgb | alpha) & TextureSample;
        if (program == Program::Surface && slot == 2)
            return surface == SurfaceMode::Shore || surface == SurfaceMode::Reflection;
        return slot < stages;
    }
};

struct DrawState;
MaterialPlan classify(const DrawState& state, unsigned count);
} // namespace Matrix::Render
