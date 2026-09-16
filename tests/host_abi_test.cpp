#include "Test.hpp"
#include "MatrixGameDll.hpp"
#include <MatrixPlatform/SharedLibrary.hpp>
#include <MatrixPlatform/File.hpp>

namespace {
constexpr std::uintptr_t token = sizeof(void*) == 8 ? std::uintptr_t{0x12345678} << (sizeof(void*) == 8 ? 32 : 0) : 0x12345678;
bool released = false;
float progress = 0;
RobotSoundHandle MATRIX_CALL sound(RobotChar*, int group, int loop) { return group == 7 && loop == 1 ? token : 0; }
void MATRIX_CALL destroy(RobotSoundHandle value) { released = value == token; }
void MATRIX_CALL update(float value) { progress = value; }
}
int main(int argc, char** argv) {
    CHECK(argc == 2);
    for (int iteration = 0; iteration < 2; ++iteration) {
        Matrix::IO::SharedLibrary library(Matrix::IO::pathFromUtf8(argv[1]));
        using Entry = SMGDRobotInterface* (MATRIX_ENTRY*)();
        auto get = library.function<Entry>("GetRobotInterface");
        rejects<std::exception>([&] { library.function<Entry>("MissingEntryPoint"); });
        auto* api = get();
        CHECK(api && api->m_Support() == SUPE_OK);
        SMGDRangersInterface callbacks{};
        callbacks.m_SoundCreate = sound; callbacks.m_SoundDestroy = destroy; callbacks.m_ProgressBar = update;
        api->m_Init(&callbacks);
        auto settings = SRobotsSettings::generate_default_settings();
        CHECK(settings.FDirect3D == 0 && settings.FD3DDevice == 0 && settings.m_ResolutionX == 0);
        settings.FDirect3D = token; settings.FD3DDevice = token + 1;
        std::basic_string<RobotChar> map;
        for (auto c : std::u16string(u"Карта \U0001f916")) map.push_back(static_cast<RobotChar>(c));
        SRobotGameState state{};
        released = false; progress = 0;
        CHECK(api->m_Run(reinterpret_cast<RobotInstance>(token), reinterpret_cast<RobotWindow>(token + 1),
            map.data(), &settings, nullptr, nullptr, nullptr, nullptr, nullptr, &state) == 3);
        CHECK(state.m_Time == 123 && released && progress == .5f);
        settings.m_FSAASamples = -1; released = false;
        CHECK(api->m_Run(reinterpret_cast<RobotInstance>(token), reinterpret_cast<RobotWindow>(token + 1),
            map.data(), &settings, nullptr, nullptr, nullptr, nullptr, nullptr, &state) == 100);
        CHECK(released); // internal exception was contained and its host resource released
        settings.m_FSAASamples = 0;
        CHECK(api->m_Run(reinterpret_cast<RobotInstance>(token), reinterpret_cast<RobotWindow>(token + 1),
            map.data(), &settings, nullptr, nullptr, nullptr, nullptr, nullptr, &state) == 3);
        api->m_Deinit();
    }
}
