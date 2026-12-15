#include <input.hpp>
#include <MatrixConfig.hpp>
#ifdef MATRIX_HOSTED
#include "HostServices.hpp"
#endif

extern CMatrixConfig g_Config;
namespace Input {
bool isKeyPressed(EKeyAction action) {
#ifdef MATRIX_HOSTED
    // Manual driving gestures add to the configured keys. Releasing a touch
    // must not release a physical key held at the same time.
    if (action >= KA_UNIT_FORWARD && action <= KA_UNIT_RIGHT && Matrix::Host::pilotAction(action))
        return true;
#endif
    return action >= 0 && action < KA_LAST && isVKeyPressed(g_Config.m_KeyActions[action]);
}
}
