// MatrixGame - SR2 Planetary battles engine
// Licensed under GPLv2 or any later version; see LICENSE.
#pragma once
#include "Touch.hpp"

class CFormMatrixGame;

namespace Input {
// One input state for the lifetime of the active game form. Physical keys
// remain independent of touch actions, including when both are held.
class BattleInput {
    CFormMatrixGame* form = nullptr;
    float wheel = 0;
    bool drawn = false;
    void cancel();
    void dispatch(const MatrixEvent& event);

public:
    TouchControls touch;
    bool scrolling = false;
    void attach(CFormMatrixGame& game);
    void detach() noexcept;
    void process(const MatrixEvent* events, int count, int& elapsedMs, bool edgeScroll);
    void frameDrawn() { drawn = true; }
};
}
