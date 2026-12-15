// MatrixGame - SR2 Planetary battles engine
// Licensed under GPLv2 or any later version; see LICENSE.
#pragma once

struct MatrixCursorSheet;
struct MatrixError;
struct MatrixLaunch;

namespace Matrix::Host {
inline constexpr int MinWidth = 1024, MinHeight = 720;
bool validateLaunch(const MatrixLaunch* launch, MatrixError* error) noexcept;
bool supportsCursor() noexcept;
bool setCursor(const MatrixCursorSheet* sheet, int frame) noexcept;
void screenshot() noexcept;
}
