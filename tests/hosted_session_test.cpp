// MatrixGame - SR2 Planetary battles engine
// Licensed under GPLv2 or any later version; see LICENSE.
#include "Session.hpp"
#include "MatrixMap.hpp"
#include "MatrixLogic.hpp"
#include "MatrixObjectBuilding.hpp"
#include "MatrixRobot.hpp"
#include "input.hpp"
#include "Target.h"
#include "Test.hpp"
#include <MatrixPlatform/File.hpp>
#include <MatrixPlatform/Input.hpp>
#include <algorithm>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <memory>
#include <set>

namespace {
namespace fs = std::filesystem;
using Matrix::Input::Key;

struct Output {
    fs::path directory;
    Output() {
        directory = fs::temp_directory_path() /
            ("matrix-battle-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        CHECK(fs::create_directory(directory));
    }
    ~Output() {
        std::error_code ec;
        fs::remove_all(directory, ec);
    }
};

int renderErrors;
struct Device {
    static void commit() { sg_commit(); ++host.frame; }
    inline static MatrixRenderDevice host{0, 0, commit};
    Device() { setup(); }
    static void setup() {
        sg_desc desc{};
        desc.image_pool_size = 4096;
        desc.view_pool_size = 8192;
        desc.pipeline_pool_size = 1024;
        desc.sampler_pool_size = 256;
        desc.buffer_pool_size = 4096;
        desc.uniform_buffer_size = 16 * 1024 * 1024;
        desc.environment.defaults.color_format = SG_PIXELFORMAT_RGBA8;
        desc.environment.defaults.depth_format = SG_PIXELFORMAT_DEPTH_STENCIL;
        desc.environment.defaults.sample_count = 1;
        desc.logger.func = [](const char*, uint32_t level, uint32_t item, const char* message,
                              uint32_t line, const char*, void*) {
            if (level <= 1 && renderErrors++ < 10)
                std::cerr << "Sokol error " << item << " at " << line << ": " << (message ? message : "") << '\n';
        };
        sg_setup(&desc);
        CHECK(sg_isvalid());
        ++host.generation;
    }
    static void reset() { sg_shutdown(); setup(); }
    ~Device() { sg_shutdown(); }
};

struct Callbacks {
    bool invalid = false, rejectText = false, resetWhileLoading = false;
    int tick = 0, begin = 0, texts = 0, screenshots = 0, cursorFrames = 0;
    float progress = 0, music = 1;
    std::set<std::uintptr_t> images, sounds;
} observed;
RobotSoundHandle MATRIX_CALL createSound(RobotChar*, int, int) {
    static RobotSoundHandle id = ~RobotSoundHandle(0);
    observed.sounds.insert(id);
    return id--;
}
void MATRIX_CALL destroySound(RobotSoundHandle sound) {
    if (!observed.sounds.erase(sound)) observed.invalid = true;
}
void MATRIX_CALL playSound(RobotSoundHandle sound) {
    if (!observed.sounds.count(sound)) observed.invalid = true;
}
int MATRIX_CALL playing(RobotSoundHandle sound) { playSound(sound); return 0; }
void MATRIX_CALL setValue(RobotSoundHandle sound, float) { playSound(sound); }
float MATRIX_CALL getValue(RobotSoundHandle sound) { playSound(sound); return 1; }
void MATRIX_CALL text(const RobotChar*, const RobotChar*, std::uint32_t, int width, int height,
                      int, int, int, int, int, Base::CRect*, SMGDRangersInterfaceText* result) {
    // Match the host's ownership and pitch even without actual font assets.
    width = width > 0 ? width : 64;
    height = height > 0 ? height : 20;
    auto* bytes = new std::uint8_t[std::size_t(width) * height * 4]{};
    auto handle = reinterpret_cast<std::uintptr_t>(bytes);
    *result = {handle, bytes, std::uint32_t(width * 4), width, height};
    if (observed.rejectText) result->m_Pitch = 0;
    observed.images.insert(handle);
    ++observed.texts;
}
void MATRIX_CALL freeText(SMGDRangersInterfaceText* image) {
    if (!observed.images.erase(image->m_Image)) observed.invalid = true;
    else delete[] image->m_Buf;
    *image = {};
}
void MATRIX_CALL progress(float fraction) {
    // The host pumps events and can restore the graphics device here.
    if (observed.resetWhileLoading && observed.progress < .9f && fraction >= .9f)
        Device::reset();
    observed.progress = fraction;
}
void MATRIX_CALL tick() { ++observed.tick; }
void MATRIX_CALL begin() { ++observed.begin; }
float MATRIX_CALL musicVolume() { return observed.music; }
void MATRIX_CALL setMusicVolume(float value) { observed.music = value; }
int MATRIX_ENTRY cursor(const MatrixCursorSheet* sheet, int frame) {
    if (sheet) {
        if (!sheet->rgba || sheet->pitch < 4 * sheet->size || sheet->columns <= 0 ||
            sheet->size <= 0 || sheet->count <= 0) observed.invalid = true;
        observed.cursorFrames = sheet->count;
    }
    if (frame < -1 || frame >= observed.cursorFrames) observed.invalid = true;
    return 1;
}
void MATRIX_ENTRY screenshot() { ++observed.screenshots; }
int MATRIX_ENTRY copyScreen(void* pixels, int, int height, int pitch) {
    std::memset(pixels, 0x7f, std::size_t(height) * pitch);
    return 1;
}

void battle(MatrixLaunch launch, const std::string& map, int frames, int expectedResult = 0, bool pilot = false) {
    std::cerr << "Loading " << map << '\n';
    observed = {};
    observed.resetWhileLoading = expectedResult == 1;
    auto target = *launch.target;
    target.generation = Device::host.generation;
    launch.target = &target;
    auto name = Base::robotText(Matrix::Text::fromUtf8(map));
    launch.map = name.c_str();
    MatrixError error{};
    MatrixSession* session = matrix_session_begin(&launch, &error);
    if (!session) throw std::runtime_error(error.message);
    const auto release = [](MatrixSession* s) { matrix_session_end(s, nullptr, nullptr); };
    std::unique_ptr<MatrixSession, decltype(release)> owner(session, release);
    CHECK(!matrix_session_begin(&launch, nullptr));
    CHECK(observed.begin == 1 && observed.progress > .9f);
    if (observed.resetWhileLoading) CHECK(target.generation != Device::host.generation);
    CHECK(observed.texts > 0);
    if (launch.cursor) CHECK(observed.cursorFrames > 0);

    const auto step = [&](int elapsed, std::initializer_list<MatrixEvent> events) {
        const int status = matrix_session_step(session, elapsed, 0, events.begin(), int(events.size()), &error);
        if (status == MatrixFailure) throw std::runtime_error(error.message);
        return status;
    };
    const auto press = [&](Key code) {
        return step(0, {{MatrixKeyDown, code, 0, 0, 0, 0}, {MatrixKeyUp, code, 0, 0, 0, 0}});
    };
    const auto draw = [&] {
        target.generation = Device::host.generation;
        if (matrix_session_draw(session, launch.target, &error) == MatrixFailure)
            throw std::runtime_error(error.message);
        Device::commit();
    };

    CHECK(step(10, {{MatrixMotion, 0, 512, 384, 0, 0}}) == MatrixRunning);
    draw();
    CHECK(step(10, {{MatrixFocus, 0, 0, 0, 0, 0}}) == MatrixRunning);
    const int paused = observed.tick;
    CHECK(step(5000, {}) == MatrixRunning);
    CHECK(observed.tick == paused);
    CHECK(step(5000, {{MatrixFocus, 1, 0, 0, 0, 0}}) == MatrixRunning);
    CHECK(press(Key::F9) == MatrixRunning && observed.screenshots == 1);
    CHECK(press(Key::Enter) == MatrixRunning);
    CHECK(step(16, {{MatrixPan, 0, 0, 0, 10, 5}, {MatrixWheel, 0, 512, 384, 0, 1}}) == MatrixRunning);
    if (expectedResult == 4) {
        // Custom maps can have unmatched lightning endpoints. A matched
        // pair must also survive one endpoint expiring before its partner.
        const auto pos = g_MatrixMap->m_Camera.GetFrustumCenter();
        g_MatrixMap->AddEffectSpawner(pos.x, pos.y, 50, 0, L"4,20,40,orphan,100,FFFFFFFF,2,1");
        g_MatrixMap->AddEffectSpawner(pos.x + 20, pos.y, 50, 0, L"4,20,40,pair,100,FFFFFFFF,2,1");
        g_MatrixMap->AddEffectSpawner(pos.x + 60, pos.y, 50, 160, L"4,20,40,pair,100,FFFFFFFF,2,1");
        const auto lightningCount = [] {
            int count = 0;
            for (auto *effect = g_MatrixMap->m_EffectsFirst; effect; effect = effect->m_Next)
                if (effect->GetType() == EFFECT_LIGHTENING) ++count;
            return count;
        };
        for (int i = 0; i < 5; ++i) CHECK(step(20, {}) == MatrixRunning);
        CHECK(lightningCount() == 1);
        for (int i = 0; i < 15; ++i) CHECK(step(20, {}) == MatrixRunning);
        CHECK(lightningCount() == 0);

        // The Training base starts selected. Only visible queue portraits
        // accept clicks, including the small slots and the promoted robot.
        auto* base = g_MatrixMap->GetPlayerSide()->m_ActiveObject;
        CHECK(base && base->IsBuilding());
        const auto& queue = base->AsBuilding()->m_BS;
        const auto click = [&](int x, int y) {
            CHECK(step(20, {{MatrixButtonDown, Key::MouseLeft, x, y, 0, 0},
                            {MatrixButtonUp, Key::MouseLeft, x, y, 0, 0}}) == MatrixRunning);
            draw();
        };
        draw();
        click(938, 633); // constructor
        click(778, 549); // increase quantity to three
        click(778, 549);
        click(837, 564); // build
        CHECK(queue.GetItemsCnt() == 3);
        click(685, 682); // cancel the second robot
        CHECK(queue.GetItemsCnt() == 2);
        click(700, 640);
        CHECK(queue.GetItemsCnt() == 1);
        click(700, 640);
        CHECK(queue.GetItemsCnt() == 0);
    }
    if (expectedResult) {
        CHECK(step(10, {{MatrixButtonDown, Key::MouseLeft, 420, 325, 0, 0},
                        {MatrixMotion, 0, 520, 425, 0, 0},
                        {MatrixButtonUp, Key::MouseLeft, 520, 425, 0, 0}}) == MatrixRunning);
        CHECK(step(10, {{MatrixButtonDown, Key::MouseMiddle, 420, 325, 0, 0},
                        {MatrixFocus, 0, 0, 0, 0, 0}, {MatrixFocus, 1, 0, 0, 0, 0}}) == MatrixRunning);
    }
    if (pilot) {
        auto& player = *g_MatrixMap->GetPlayerSide();
        auto* robot = CMatrixMapStatic::GetFirstLogic();
        while (robot && (!robot->IsLiveRobot() || robot->GetSide() != player.m_Id))
            robot = robot->GetNextLogic();
        CHECK(robot);
        player.CreateGroupFromCurrent(robot);
        player.Select(ROBOT, nullptr);
        CHECK(press(Key::Enter) == MatrixRunning);
        CHECK(player.IsRobotMode());
        const auto& unit = *robot->AsRobot();
        const float startX = unit.m_PosX, startY = unit.m_PosY;
        CHECK(step(20, {{MatrixPan, 0, 0, 0, -3, 5}}) == MatrixRunning);
        CHECK(!Input::isKeyPressed(KA_UNIT_FORWARD) && !Input::isKeyPressed(KA_UNIT_RIGHT));
        CHECK(step(20, {{MatrixPan, 0, 0, 0, -48, 65}}) == MatrixRunning);
        CHECK(Input::isKeyPressed(KA_UNIT_FORWARD) && Input::isKeyPressed(KA_UNIT_RIGHT));
        for (int i = 0; i < 10; ++i) CHECK(step(20, {}) == MatrixRunning);
        CHECK(unit.m_PosX != startX || unit.m_PosY != startY);
        CHECK(step(20, {{MatrixPan, 0, 0, 0, 135, -135}}) == MatrixRunning);
        CHECK(Input::isKeyPressed(KA_UNIT_BACKWARD) && Input::isKeyPressed(KA_UNIT_LEFT));
        CHECK(step(20, {{MatrixKeyDown, Key::Left, 0, 0, 0, 0},
                        {MatrixPanEnd, 0, 0, 0, 0, 0}}) == MatrixRunning);
        CHECK(!Input::isKeyPressed(KA_UNIT_BACKWARD) && !Input::isKeyPressed(KA_UNIT_LEFT));
        CHECK(Input::isVKeyPressed(Key::Left));
        CHECK(step(20, {{MatrixPan, 0, 0, 0, 40, 50},
                        {MatrixFocus, 0, 0, 0, 0, 0}, {MatrixFocus, 1, 0, 0, 0, 0}}) == MatrixRunning);
        CHECK(!Input::isKeyPressed(KA_UNIT_FORWARD) && !Input::isKeyPressed(KA_UNIT_LEFT));
        CHECK(!Input::isVKeyPressed(Key::Left));
        CHECK(press(Key::Escape) == MatrixRunning && !player.IsArcadeMode());
    }
    int status = MatrixRunning;
    for (int i = 0; i < frames && status == MatrixRunning; ++i) {
        status = step(20, {});
        if (status == MatrixRunning) draw();
    }
    CHECK(observed.tick > paused);
    if (expectedResult) {
        const auto key = [&](Key code) {
            CHECK(press(code) == MatrixRunning);
            draw();
        };
        CHECK(status == MatrixRunning);
        if (expectedResult == 1) {
            // Simulate mobile graphics context loss between two live frames.
            Device::reset();
            draw();
        }
        if (expectedResult == 4) {
            key(Key::Escape);
            key(Key::R);
            key(Key::Enter); // restart and return to the briefing
            key(Key::Enter);
            CHECK(step(20, {}) == MatrixRunning);
        }
        key(Key::Escape);
        key(expectedResult == 4 ? Key::S : Key::E);
        key(Key::Enter); // confirmation opens the statistics dialog
        CHECK(press(Key::Enter) == expectedResult);
    } else if (status == MatrixRunning) {
        CHECK(step(0, {{MatrixClose, 0, 0, 0, 0, 0}}) == 0);
    }
    SRobotGameState stats{};
    if (matrix_session_end(owner.release(), &stats, &error) == MatrixFailure)
        throw std::runtime_error(error.message);
    CHECK(observed.images.empty() && observed.sounds.empty() && !observed.invalid);
    CHECK(stats.m_BuildRobot >= 0 && stats.m_KillRobot >= 0 && stats.m_BuildTurret >= 0 &&
          stats.m_KillTurret >= 0 && stats.m_KillBuilding >= 0);
    CHECK(renderErrors == 0);
    std::cerr << "Finished " << map << " (" << observed.tick << " updates, "
              << observed.texts << " text images, battle time " << stats.m_Time << " ms)\n";
}
}

int main(int argc, char** argv) {
    try {
        CHECK(argc >= 2 && argc <= 5);
        const auto initial = fs::current_path();
        Output output;
        Device device;
        const auto path = Matrix::IO::pathToUtf8(output.directory);
        auto language = Base::robotText(L"Rus");
        auto briefing = Base::robotText(L"321Брифинг");
        auto victory = Base::robotText(L"Победа");
        auto defeat = Base::robotText(L"Поражение");
        auto planet = Base::robotText(L"Планета");
        auto invalid = Base::robotText(L"MissingSessionTest.cmap");
        auto settings = SRobotsSettings::generate_default_settings();
        settings.m_ResolutionX = 1024;
        settings.m_ResolutionY = 768;
        SMGDRangersInterface callbacks{nullptr, createSound, destroySound, playSound, playing,
            setValue, setValue, getValue, getValue, text, freeText, progress, tick, begin, musicVolume, setMusicVolume};
        MatrixRenderTarget target{};
        target.device = &Device::host;
        target.generation = Device::host.generation;
        target.pass.swapchain.width = target.width = settings.m_ResolutionX;
        target.pass.swapchain.height = target.height = settings.m_ResolutionY;
        target.pass.swapchain.color_format = target.color = SG_PIXELFORMAT_RGBA8;
        target.pass.swapchain.depth_format = SG_PIXELFORMAT_DEPTH_STENCIL;
        target.pass.swapchain.sample_count = target.samples = 1;
        MatrixLaunch launch{MatrixSessionVersion, sizeof(MatrixLaunch), sizeof(settings), 721,
            argv[1], path.c_str(), invalid.c_str(), language.c_str(), briefing.c_str(), victory.c_str(),
            defeat.c_str(), planet.c_str(), &settings, &callbacks, &target, nullptr, screenshot, copyScreen, nullptr};
        if (argc > 2) {
            CHECK(argc != 5 || std::string(argv[4]) == "pilot");
            battle(launch, argv[2], argc >= 4 ? std::stoi(argv[3]) : 50, 0, argc == 5);
        } else {
            MatrixError error{};
            MatrixLaunch incompatible = launch;
            ++incompatible.version;
            CHECK(!matrix_session_begin(&incompatible, &error) && error.message[0]);
            CHECK(!matrix_session_begin(&launch, &error) && error.message[0]);
            CHECK(observed.images.empty() && observed.sounds.empty());

            // A callback can fail after numerous game and GPU resources have
            // been allocated. The partial load must release its host buffers
            // and leave the process ready for a second attempt.
            auto training = Base::robotText(L"training.cmap");
            launch.map = training.c_str();
            observed.rejectText = true;
            CHECK(!matrix_session_begin(&launch, &error) && error.message[0]);
            CHECK(observed.texts > 0 && observed.images.empty() && observed.sounds.empty());
            CHECK(!observed.invalid);
            battle(launch, "training.cmap", 40, 4);
            launch.cursor = cursor;
            battle(launch, "Atoll.cmap", 40, 1);
        }
        CHECK(fs::current_path() == initial);
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Session test failed: " << e.what() << '\n';
        return 1;
    }
}
