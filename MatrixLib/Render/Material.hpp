// MatrixGame - SR2 Planetary battles engine
// Licensed under GPLv2 or any later version; see LICENSE.
#pragma once

#include "Backend.hpp"

namespace Matrix::Render {
enum class Program { Combiner, Modulate, Surface, Count };
// Kept in sync with surface_fs in Battle.glsl.
enum class SurfaceMode { Mask = 1, Water, Shore, Reflection };
enum Term { Invalid = -1, Diffuse = 1, TextureSample = 2, Factor = 4 };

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

MaterialPlan classify(const std::array<Stage, MaxStages>& stages, unsigned count);
} // namespace Matrix::Render
