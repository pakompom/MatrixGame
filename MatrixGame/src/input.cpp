#include "input.hpp"
#include "MatrixConfig.hpp"

extern CMatrixConfig g_Config;
namespace Input {
float actionStrength(EKeyAction action) {
    if (action < 0 || action >= KA_LAST) return 0;
    if (isVKeyPressed(g_Config.m_KeyActions[action])) return 1;
#ifdef MATRIX_HOSTED
    if (action >= KA_UNIT_FORWARD && action <= KA_FIRE) return touchStrength(action);
#endif
    return 0;
}

bool isKeyPressed(EKeyAction action) { return actionStrength(action) > 0; }
}
