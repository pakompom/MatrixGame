// MatrixGame - SR2 Planetary battles engine
// Licensed under GPLv2 or any later version; see LICENSE.
#include "BattleInput.hpp"
#include "MatrixFormGame.hpp"
#include "MatrixMap.hpp"
#include "MatrixMultiSelection.hpp"
#include "Interface/CInterface.h"
#include "input.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace Input {
namespace { BattleInput* current; }

void BattleInput::attach(CFormMatrixGame& game) {
    form = &game;
    current = this;
}
void BattleInput::detach() noexcept {
    if (current == this) current = nullptr;
}

bool edgeScroll() noexcept { return current && current->scrolling && !usingTouch(); }
bool usingTouch() noexcept { return current && current->touch.active; }
float touchScale() noexcept { return current ? current->touch.scale() : 1.f; }
float touchStrength(EKeyAction action) noexcept { return current ? current->touch.strength(action) : 0; }
void drawTouchControls() { if (current) current->touch.draw(); }

void BattleInput::cancel() {
    touch.reset();
    clear();
    wheel = 0;
    g_MatrixMap->m_VKeyDown = 0;
    g_MatrixMap->MouseCam(false);
    RESETFLAG(g_IFaceList->m_IfListFlags, MINIMAP_BUTTON_DOWN | MINIMAP_ENABLE_DRAG);
    if (auto*& selection = CMultiSelection::m_GameSelection) {
        selection->End(false);
        selection = nullptr;
    }
}

void BattleInput::dispatch(const MatrixEvent& e) {
    switch (e.kind) {
    case MatrixKeyDown:
    case MatrixKeyUp:
        if (e.kind == MatrixKeyDown && e.code == Key::Escape && touch.back()) break;
        if (e.code > 0 && e.code <= 255) form->Keyboard(e.kind == MatrixKeyDown, std::uint8_t(e.code));
        break;
    case MatrixFingerDown:
    case MatrixFingerMove:
    case MatrixFingerUp:
        if (drawn) touch.contact(*form, e);
        break;
    case MatrixMotion:
    case MatrixButtonDown:
    case MatrixButtonDouble:
    case MatrixButtonUp: {
        if (touch.active) {
            touch.reset();
            touch.active = false;
        }
        if (e.kind == MatrixMotion || g_MatrixMap->m_Cursor.GetPos() != Base::CPoint(e.x, e.y))
            form->MouseMove(e.x, e.y);
        if (e.kind == MatrixMotion || e.code <= 0 || e.code > 6) break;
        // A button can arrive between frames before hover/trace has run.
        g_IFaceList->UpdatePointerFocus();
        if (drawn && g_IFaceList->m_InFocus == UNKNOWN) g_MatrixMap->UpdatePointerTrace();
        const auto status = e.kind == MatrixButtonUp ? B_UP : e.kind == MatrixButtonDouble ? B_DOUBLE : B_DOWN;
        form->MouseKey(status, e.code, e.x, e.y);
        break;
    }
    case MatrixWheel:
        if (std::isfinite(e.value)) {
            wheel += std::clamp(e.value, -16.f, 16.f);
            const int steps = int(wheel);
            wheel -= float(steps);
            if (steps) form->MouseKey(B_WHEEL, steps, e.x, e.y);
        }
        break;
    default: throw std::invalid_argument("Invalid battle input event");
    }
}

void BattleInput::process(const MatrixEvent* events, int count, int& elapsedMs, bool edgeScroll) {
    scrolling = edgeScroll;
    const auto exiting = [] { return FLAG(g_Flags, GFLAG_EXITLOOP | GFLAG_APPCLOSE); };
    for (int i = 0; i < count && !exiting(); ++i) {
        const auto& e = events[i];
        if (e.kind == MatrixClose) SETFLAG(g_Flags, GFLAG_APPCLOSE);
        else if (e.kind == MatrixCancel) cancel();
        else if (e.kind == MatrixFocus) {
            elapsedMs = 0;
            if (!e.code) cancel();
            INITFLAG(g_Flags, GFLAG_APPACTIVE, e.code != 0);
            form->SystemEvent(e.code ? SYSEV_ACTIVATED : SYSEV_DEACTIVATING);
        }
        else if (FLAG(g_Flags, GFLAG_APPACTIVE)) dispatch(e);
    }
    if (!exiting() && touch.active && FLAG(g_Flags, GFLAG_APPACTIVE)) touch.update(elapsedMs);
}
}
