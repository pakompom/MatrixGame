// MatrixGame - SR2 Planetary battles engine
// Licensed under GPLv2 or any later version; see LICENSE.
#pragma once

#include <stdbool.h>
#include <sokol_gfx.h>

// The host owns the attachments and submits the completed frame. The depth
// attachment must include stencil, with the same sample count as the color.
typedef struct MatrixRenderTarget {
    sg_pass pass;
    sg_pixel_format color;
    int samples;
    int width;
    int height;
    bool (*read_rgba)(sg_image color, void* dest, int width, int height);
    uint32_t generation;
} MatrixRenderTarget;
