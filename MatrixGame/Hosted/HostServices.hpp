// MatrixGame - SR2 Planetary battles engine
// Licensed under GPLv2 or any later version; see LICENSE.
#pragma once

namespace Matrix::Host {
// Coordinates and image dimensions are in the battle's logical pixels.
bool edgeScroll() noexcept;
void warpPointer(int x, int y) noexcept;
void screenshot() noexcept;
bool copyScreenPixels(void* rgba, int width, int height, int pitch) noexcept;
}
