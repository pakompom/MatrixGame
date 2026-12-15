// MatrixGame - SR2 Planetary battles engine
// Licensed under GPLv2 or any later version; see LICENSE.
#pragma once

struct MatrixCursorSheet;

namespace Matrix::Host {
bool supportsCursor() noexcept;
bool setCursor(const MatrixCursorSheet* sheet, int frame) noexcept;
void screenshot() noexcept;
}
