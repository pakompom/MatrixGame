// Test plugin only. This target deliberately has a different name from the game.
#include "MatrixGameDll.hpp"
#include "RunGate.hpp"
#include <stdexcept>
#include <MatrixPlatform/Text.hpp>

namespace {
SMGDRangersInterface* callbacks = nullptr;
void MATRIX_CALL initialize(SMGDRangersInterface* host) { callbacks = host; }
void MATRIX_CALL finalize() { callbacks = nullptr; }
int MATRIX_CALL support() { return SUPE_OK; }
int MATRIX_CALL run(RobotInstance instance, RobotWindow window, RobotChar* map, SRobotsSettings* settings,
                   RobotChar*, RobotChar*, RobotChar*, RobotChar*, RobotChar*, SRobotGameState* state) {
    static Matrix::Runtime::RunGate gate;
    RobotSoundHandle token = 0;
    return gate.invoke([&] {
        // Validate the actual function-table ABI, including high pointer bits.
        if (!callbacks || !settings || !state || !map) return 101;
        if (reinterpret_cast<std::uintptr_t>(instance) != settings->FDirect3D ||
            reinterpret_cast<std::uintptr_t>(window) != settings->FD3DDevice) return 102;
        std::u16string units;
        for (auto* p = map; *p; ++p) units.push_back(static_cast<char16_t>(*p));
        if (Matrix::Text::fromUtf16(units) != L"Карта \U0001f916") return 103;
        token = callbacks->m_SoundCreate(map, 7, 1);
        if (token != settings->FDirect3D) return 104;
        if (settings->m_FSAASamples == -1) throw std::runtime_error("Injected fixture failure");
        callbacks->m_ProgressBar(.5f);
        state->m_Time = 123;
        return 3;
    }, [&] { if (token) callbacks->m_SoundDestroy(token); });
}
SMGDRobotInterface api{initialize, finalize, support, run};
}
extern "C" MATRIX_EXPORT SMGDRobotInterface* MATRIX_ENTRY GetRobotInterface() { return &api; }
