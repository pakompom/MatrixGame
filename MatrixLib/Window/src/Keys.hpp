#pragma once
#include <MatrixPlatform/Input.hpp>
#include <SDL3/SDL_keyboard.h>
namespace Matrix::Windowing {
Input::Key translateKey(SDL_Keycode key, SDL_Scancode scan);
}
