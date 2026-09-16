#include <input.hpp>
#include <MatrixConfig.hpp>

extern CMatrixConfig g_Config;
namespace Input {
bool isKeyPressed(EKeyAction action) {
    return action >= 0 && action < KA_LAST && isVKeyPressed(g_Config.m_KeyActions[action]);
}
}
