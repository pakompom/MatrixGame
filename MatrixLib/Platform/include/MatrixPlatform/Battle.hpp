// MatrixGame - SR2 Planetary battles engine
// Copyright (C) 2012, Elemental Games, Katauri Interactive, CHK-Games
// Licensed under GPLv2 or any later version
// Refer to the LICENSE file included

#pragma once

#include <MatrixPlatform/Export.hpp>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace Base { class CRect; }
#ifdef _WIN32
using RobotChar = wchar_t;
#else
using RobotChar = char16_t;
#endif
using RobotSoundHandle = std::uintptr_t;
// Host strings are UTF-16 code units on every platform, never native UTF-32.
static_assert(sizeof(RobotChar) == 2);

struct SRobotsSettings {
    std::uintptr_t FDirect3D;
    std::uintptr_t FD3DDevice;
    // можно менять во время игры
    bool m_ShowStencilShadows;
    bool m_ShowProjShadows;
    bool m_IzvratMS;  // извратный selection объектов

    // нужен рестарт
    bool m_LandTexturesGloss;
    bool m_ObjTexturesGloss;
    bool m_SoftwareCursor;
    std::uint8_t m_SkyBox;       // 0 - none, 1 - dds (low quality), 2 - png (high quality)
    std::uint8_t m_RobotShadow;  // 0 - none, 1 - stencil

    int m_BPP;  // 16, 32
    int m_ResolutionX;
    int m_ResolutionY;
    int m_RefreshRate;  // 0-default

    float m_Brightness;
    float m_Contrast;

    int m_FSAASamples;
    int m_AFDegree;
    float m_MaxDistance;
    bool m_VSync;

    // Remain an aggregate so zero-initialized settings retain their ABI.
    static SRobotsSettings generate_default_settings()
    {
        SRobotsSettings settings{};

        settings.m_ShowStencilShadows = 1;
        settings.m_ShowProjShadows = 1;
        settings.m_IzvratMS = 0;
        settings.m_LandTexturesGloss = 1;
        settings.m_ObjTexturesGloss = 1;
        settings.m_SoftwareCursor = 0;
        settings.m_SkyBox = 2;
        settings.m_RobotShadow = 1;
        settings.m_BPP = 32;
        settings.m_RefreshRate = 0;
        settings.m_Brightness = 0.5;
        settings.m_Contrast = 0.5;
        settings.m_FSAASamples = 0;
        settings.m_AFDegree = 0;
        settings.m_MaxDistance = 1;
        settings.m_VSync = 1;

        return settings;
    }
};

struct SRobotGameState {
    int m_Time;
    int m_BuildRobot;
    int m_KillRobot;
    int m_BuildTurret;
    int m_KillTurret;
    int m_KillBuilding;
};

struct SMGDRangersInterfaceText;

struct SMGDRangersInterface {
    void(MATRIX_CALL *m_Sound)(RobotChar *path);

    RobotSoundHandle(MATRIX_CALL *m_SoundCreate)(RobotChar *path, int group, int loop);
    void(MATRIX_CALL *m_SoundDestroy)(RobotSoundHandle id);
    void(MATRIX_CALL *m_SoundPlay)(RobotSoundHandle id);
    int(MATRIX_CALL *m_SoundIsPlay)(RobotSoundHandle id);
    void(MATRIX_CALL *m_SoundVolume)(RobotSoundHandle id, float vol);
    void(MATRIX_CALL *m_SoundPan)(RobotSoundHandle id, float pan);
    float(MATRIX_CALL *m_SoundGetVolume)(RobotSoundHandle id);
    float(MATRIX_CALL *m_SoundGetPan)(RobotSoundHandle id);

    void(MATRIX_CALL *m_RangersText)(const RobotChar *text, const RobotChar *font, std::uint32_t color, int sizex, int sizey, int alignx, int aligny,
                                   int wordwrap, int smex, int smy, Base::CRect *clipr, SMGDRangersInterfaceText *it);
    void(MATRIX_CALL *m_RangersTextClear)(SMGDRangersInterfaceText *it);

    void(MATRIX_CALL *m_ProgressBar)(float val);

    void(MATRIX_CALL *m_Takt)(void);

    void(MATRIX_CALL *m_Begin)(void);

    float(MATRIX_CALL *m_MusicVolumeGet)(void);
    void(MATRIX_CALL *m_MusicVolumeSet)(float val);
};

struct SMGDRangersInterfaceText {
    std::uintptr_t m_Image;
    std::uint8_t *m_Buf;
    std::uint32_t m_Pitch;
    int m_SizeX;
    int m_SizeY;
};

// Preserve the x86 host layout and widen only pointer-bearing fields on 64-bit.
static_assert(std::is_standard_layout_v<SRobotsSettings>);
static_assert(sizeof(bool) == 1 && sizeof(int) == 4 && sizeof(float) == 4);
static_assert(offsetof(SRobotsSettings, m_ShowStencilShadows) == 2 * sizeof(void*));
static_assert(offsetof(SRobotsSettings, m_BPP) == 2 * sizeof(void*) + 8);
static_assert(offsetof(SRobotsSettings, m_VSync) == 2 * sizeof(void*) + 44);
static_assert(sizeof(SRobotsSettings) == 2 * sizeof(void*) + 48);
static_assert(sizeof(SRobotGameState) == 24);
static_assert(sizeof(SMGDRangersInterface) == 16 * sizeof(void*));
static_assert(offsetof(SMGDRangersInterfaceText, m_Buf) == sizeof(void*));
