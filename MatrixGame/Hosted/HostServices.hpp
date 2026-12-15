// MatrixGame - SR2 Planetary battles engine
// Licensed under GPLv2 or any later version; see LICENSE.
#pragma once

// Tightly spaced square frames in a PNG atlas. The host borrows its pixels
// only while installing a new set of native cursor frames.
struct MatrixCursorSheet {
    const void* rgba;
    int pitch, size, columns, count, hotX, hotY;
};

enum EKeyAction : int;

namespace Matrix::Host {
// Coordinates and image dimensions are in the battle's logical pixels.
bool edgeScroll() noexcept;
bool pilotAction(EKeyAction action) noexcept;
bool supportsCursor() noexcept;
bool setCursor(const MatrixCursorSheet* sheet, int frame) noexcept;
void warpPointer(int x, int y) noexcept;
void screenshot() noexcept;
bool copyScreenPixels(void* rgba, int width, int height, int pitch) noexcept;
}
