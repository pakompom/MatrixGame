// MatrixGame - SR2 Planetary battles engine
// Copyright (C) 2012, Elemental Games, Katauri Interactive, CHK-Games
// Licensed under GPLv2 or any later version
// Refer to the LICENSE file included

#pragma once

#include <BaseDef.hpp>
#include <MatrixPlatform/Battle.hpp>
#include <MatrixPlatform/Text.hpp>
#ifdef _WIN32
#include <windows.h>
using RobotInstance = HINSTANCE;
using RobotWindow = HWND;
#else
using RobotInstance = void*;
using RobotWindow = void*;
#endif

namespace Base {
inline std::basic_string<RobotChar> robotText(std::wstring_view text) {
#ifdef _WIN32
    return std::wstring(text);
#else
    return Matrix::Text::toUtf16(text);
#endif
}
}


enum ESupportError {
    SUPE_OK = 0,
    SUPE_DIRECTX = 1,        // non 9.x DirectX
    SUPE_VIDEODRIVER = 2,    // driver too old
    SUPE_VIDEOHARDWARE = 3,  // video hardware unsupported

};

struct SMGDRobotInterface {
    void(MATRIX_CALL *m_Init)(SMGDRangersInterface *ri);
    void(MATRIX_CALL *m_Deinit)();
    int(MATRIX_CALL *m_Support)();
    int(MATRIX_CALL *m_Run)(RobotInstance hinst, RobotWindow hwnd, RobotChar *map, SRobotsSettings *set, RobotChar *lang, RobotChar *txt_start,
                          RobotChar *txt_win, RobotChar *txt_loss, RobotChar *planet, SRobotGameState *rgs);
};

static_assert(sizeof(SMGDRobotInterface) == 4 * sizeof(void*));

#ifdef MATRIXGAME_EXPORTS
#define MATRIXGAMEDLL_API MATRIX_EXPORT
#else
#define MATRIXGAMEDLL_API MATRIX_IMPORT
#endif

extern "C" {
MATRIXGAMEDLL_API SMGDRobotInterface *MATRIX_ENTRY GetRobotInterface(void);
}

extern SMGDRobotInterface g_RobotInterface;
extern SMGDRangersInterface *g_RangersInterface;

// 0-exit to windows (terminate)
// 1-exit to main menu
// 2-loss
// 3-win
// 4-cancel
// +100-with error
extern int g_ExitState;
