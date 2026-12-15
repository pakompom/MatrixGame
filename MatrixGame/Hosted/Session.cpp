// MatrixGame - SR2 Planetary battles engine
// Licensed under GPLv2 or any later version; see LICENSE.
#include "Session.hpp"
#include "HostServices.hpp"

#include "MatrixGame.h"
#include "MatrixFormGame.hpp"
#include "MatrixMap.hpp"
#include "MatrixMultiSelection.hpp"
#include "Interface/CInterface.h"
#include "MatrixLogic.hpp"
#include "FormEvents.hpp"
#include "CFile.hpp"
#include "CReminder.hpp"
#include "input.hpp"
#include "stupid_logger.hpp"
#include "fps_counter.hpp"
#include <MatrixPlatform/Text.hpp>
#include <MatrixPlatform/File.hpp>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <optional>
#include <stdexcept>

SMGDRangersInterface* g_RangersInterface = nullptr;
int g_ExitState = 0;

namespace {
void report(MatrixError* error, const char* message) noexcept {
    if (error) std::snprintf(error->message, sizeof(error->message), "%s", message);
}

void reportException(MatrixError* error) noexcept {
    try { throw; }
    catch (const Base::CException& ex) {
        try { report(error, Matrix::Text::toUtf8(ex.Info()).c_str()); }
        catch (...) { report(error, "MatrixGame engine error"); }
    }
    catch (const std::exception& ex) { report(error, ex.what()); }
    catch (...) { report(error, "Unknown MatrixGame error"); }
}

std::wstring nativeText(const RobotChar* text) {
    if (!text) return {};
#ifdef _WIN32
    return text;
#else
    return Matrix::Text::fromUtf16(text);
#endif
}

void validate(const MatrixLaunch* launch) {
    if (!launch || launch->version != MatrixSessionVersion || launch->size < offsetof(MatrixLaunch, cursor)
        || launch->settingsSize != sizeof(SRobotsSettings))
        throw std::invalid_argument("Incompatible MatrixGame host interface");
    if (!launch->dataRoot || !launch->writeRoot || !launch->map || !*launch->map
        || !launch->settings || !launch->callbacks)
        throw std::invalid_argument("Incomplete MatrixGame launch request");
    const auto& settings = *launch->settings;
    if (settings.m_ResolutionX < 1024 || settings.m_ResolutionY < 720 ||
        settings.m_ResolutionX > 16384 || settings.m_ResolutionY > 16384)
        throw std::invalid_argument("Unsupported planetary battle dimensions");
    const auto& cb = *launch->callbacks;
    if (!cb.m_SoundCreate || !cb.m_SoundDestroy || !cb.m_SoundPlay || !cb.m_SoundIsPlay ||
        !cb.m_SoundVolume || !cb.m_SoundPan || !cb.m_RangersText || !cb.m_RangersTextClear ||
        !cb.m_ProgressBar || !cb.m_Takt || !cb.m_Begin || !cb.m_MusicVolumeGet || !cb.m_MusicVolumeSet)
        throw std::invalid_argument("Missing planetary battle callback");
}

// Never allow a host callback to start a second map or destroy a session
// underneath a live call. The game itself remains single-threaded.
std::atomic_flag busy = ATOMIC_FLAG_INIT;
struct Call {
    bool acquired = !busy.test_and_set(std::memory_order_acquire);
    ~Call() { if (acquired) busy.clear(std::memory_order_release); }
};

void panCamera(float dx, float dy) {
    auto& camera = g_MatrixMap->m_Camera;
    // Use the same view-relative directions and map boundary as keyboard
    // scrolling. A drag spans the visible ground width at the current zoom.
    const auto& plane = camera.GetFrustPlaneB().norm;
    D3DXVECTOR2 forward(plane.x, plane.y);
    D3DXVec2Normalize(&forward, &forward);
    const D3DXVECTOR2 right(-forward.y, forward.x);
    const D3DXVECTOR3 offset = camera.GetLinkPoint() - camera.GetFrustumCenter();
    const float scale = 2.f * D3DXVec3Length(&offset) * std::tan(CAM_HFOV / 2.f) / g_ScreenX;
    auto position = camera.GetXYStrategy() + (right * dx - forward * dy) * scale;
    const D3DXVECTOR2 center(g_MatrixMap->m_Size.x * GLOBAL_SCALE * .5f,
                             g_MatrixMap->m_Size.y * GLOBAL_SCALE * .5f);
    const auto difference = center - position;
    const float radius = D3DXVec2Length(&difference);
    const float limit = 3.f * std::max(center.x, center.y);
    if (radius > limit) position += difference * ((radius - limit) / radius);
    camera.SetXYStrategy(position);
}
}

struct MatrixSession {
    SMGDRangersInterface callbacks;
    decltype(MatrixLaunch::warp) warp;
    decltype(MatrixLaunch::screenshot) screenshot;
    decltype(MatrixLaunch::copyScreen) copyScreen;
    decltype(MatrixLaunch::cursor) cursor;
    Base::FileEnvironment files;
    std::optional<CFormMatrixGame> form;
    Matrix::Runtime::FormEvents events;
    fps_counter<240> fps;
    bool started = false, edgeScroll = false, failed = false;
    bool pointerMoved = true, drawn = false;
    D3DXVECTOR2 drive{0, 0};

    explicit MatrixSession(const MatrixLaunch& request)
        : callbacks(*request.callbacks), warp(request.warp), screenshot(request.screenshot),
          copyScreen(request.copyScreen), cursor(request.size >= sizeof(MatrixLaunch) ? request.cursor : nullptr),
          files(Matrix::IO::pathFromUtf8(request.dataRoot), Matrix::IO::pathFromUtf8(request.writeRoot),
                std::array<std::filesystem::path, 1>{"DATA/robots.pkg"}) {}

    void start(const MatrixLaunch& request) {
        auto map = nativeText(request.map);
        auto language = nativeText(request.language);
        auto briefing = nativeText(request.briefing);
        auto victory = nativeText(request.victory);
        auto defeat = nativeText(request.defeat);
        auto planet = nativeText(request.planet);
        g_ExitState = 0;
        g_RangersInterface = &callbacks;
        started = true;
        CGame::Init(request.target, map.c_str(), request.seed, request.settings,
                    language.empty() ? nullptr : language.c_str(), briefing.c_str(),
                    victory.c_str(), defeat.c_str(), planet.c_str());
        form.emplace();
        FormChange(&*form);
        SETFLAG(g_Flags, GFLAG_APPACTIVE);
        RESETFLAG(g_Flags, GFLAG_EXITLOOP);
    }

    bool close() noexcept {
        const bool ok = !started || CGame::SafeFree();
        form.reset();
        g_RangersInterface = nullptr;
        Input::clear();
        return ok;
    }

    void pan(float dx, float dy) {
        if (FLAG(g_MatrixMap->m_Flags, MMFLAG_DIALOG_MODE)) return;
        auto& side = *g_MatrixMap->GetPlayerSide();
        if (!side.IsArcadeMode()) return panCamera(dx, dy);
        if (!side.IsRobotMode()) return;

        // GameTouch reports the inverse drag for camera panning. In direct
        // control follow the fingers, with up meaning forward. Clamp travel
        // so reversing direction never requires dragging back across the view.
        const float scale = 10.f / std::min(g_ScreenX, g_ScreenY);
        const bool forward = Matrix::Host::pilotAction(KA_UNIT_FORWARD);
        const bool backward = Matrix::Host::pilotAction(KA_UNIT_BACKWARD);
        drive.x = std::clamp(drive.x - dx * scale, -1.f, 1.f);
        drive.y = std::clamp(drive.y + dy * scale, -1.f, 1.f);
        if (!forward && Matrix::Host::pilotAction(KA_UNIT_FORWARD)) side.OnForward(true);
        if (!backward && Matrix::Host::pilotAction(KA_UNIT_BACKWARD)) side.OnBackward(true);
    }

    void dispatch(const MatrixEvent& e) {
        using namespace Matrix::Windowing;
        using Key = Matrix::Input::Key;
        const Metrics size{g_ScreenX, g_ScreenY, g_ScreenX, g_ScreenY};
        const auto send = [&](const Event& event) { events.dispatch(*form, event, size); };
        const float x = float(e.x), y = float(e.y);
        if (e.kind == MatrixClose) {
            SETFLAG(g_Flags, GFLAG_APPCLOSE);
            return;
        }
        if (e.kind == MatrixFocus) {
            if (e.code) SETFLAG(g_Flags, GFLAG_APPACTIVE);
            else {
                RESETFLAG(g_Flags, GFLAG_APPACTIVE);
                drive = {0, 0};
                g_MatrixMap->MouseCam(false);
                RESETFLAG(g_IFaceList->m_IfListFlags, MINIMAP_BUTTON_DOWN | MINIMAP_ENABLE_DRAG);
                if (CMultiSelection::m_GameSelection) {
                    CMultiSelection::m_GameSelection->End(false);
                    CMultiSelection::m_GameSelection = nullptr;
                }
                pointerMoved = true;
            }
            send(FocusEvent{e.code != 0});
            return;
        }
        if (!FLAG(g_Flags, GFLAG_APPACTIVE)) return;
        const bool atCursor = e.x == g_MatrixMap->m_Cursor.GetPosX() && e.y == g_MatrixMap->m_Cursor.GetPosY();
        switch (e.kind) {
        case MatrixKeyDown:
        case MatrixKeyUp:
            if (e.code > 0 && e.code <= 255)
                send(KeyEvent{Key(e.code), e.kind == MatrixKeyDown, false});
            break;
        case MatrixMotion:
            pointerMoved |= !atCursor;
            send(MotionEvent{x, y, 0, 0});
            break;
        case MatrixButtonDown:
        case MatrixButtonUp:
        case MatrixButtonDouble:
            if (e.code <= 0 || e.code > 6) break;
            // A tap can move, press and release between two rendered frames.
            // Recompute only the changed hit tests before routing the click.
            if (!atCursor) send(MotionEvent{x, y, 0, 0});
            if (pointerMoved || !atCursor) {
                g_IFaceList->UpdatePointerFocus();
                if (drawn && g_IFaceList->m_InFocus == UNKNOWN) g_MatrixMap->UpdatePointerTrace();
                pointerMoved = false;
            }
            send(ButtonEvent{Key(e.code), e.kind != MatrixButtonUp, e.kind == MatrixButtonDouble ? 2u : 1u, x, y});
            break;
        case MatrixWheel:
            send(WheelEvent{0, std::clamp(e.dy, -16.f, 16.f), x, y});
            break;
        case MatrixPan:
            if (std::isfinite(e.dx) && std::isfinite(e.dy)) pan(e.dx, e.dy);
            break;
        case MatrixPanEnd:
            drive = {0, 0};
            break;
        default: throw std::invalid_argument("Invalid battle input event");
        }
    }

    int step(int elapsedMs, int allowEdgeScroll, const MatrixEvent* input, int count) {
        if (elapsedMs < 0 || count < 0 || (count && !input))
            throw std::invalid_argument("Invalid battle step");
        edgeScroll = allowEdgeScroll != 0;
        for (int i = 0; i < count && !FLAG(g_Flags, GFLAG_EXITLOOP | GFLAG_APPCLOSE); ++i) {
            if (input[i].kind == MatrixFocus) elapsedMs = 0;
            dispatch(input[i]);
        }
        if (FLAG(g_Flags, GFLAG_APPACTIVE) && !FLAG(g_Flags, GFLAG_EXITLOOP | GFLAG_APPCLOSE)) {
            const int rate = FLAG(g_Flags, GFLAG_4SPEED) ? 4 : 1;
            const int delta = std::min(elapsedMs, 100 / rate) * rate;
            lgr.add_ticks(delta);
            Base::SRemindCore::Takt(delta);
            form->Takt(delta);
            if ((drive.x || drive.y) && (!g_MatrixMap->GetPlayerSide()->IsRobotMode() ||
                                         FLAG(g_MatrixMap->m_Flags, MMFLAG_DIALOG_MODE)))
                drive = {0, 0};
        }
        if (FLAG(g_Flags, GFLAG_APPCLOSE)) return 0;
        return FLAG(g_Flags, GFLAG_EXITLOOP) ? g_ExitState : MatrixRunning;
    }

    void draw(const MatrixRenderTarget& target) {
        if (!FLAG(g_Flags, GFLAG_APPACTIVE) || FLAG(g_Flags, GFLAG_EXITLOOP | GFLAG_APPCLOSE)) return;
        const bool restored = Matrix::Render::beginFrame(target);
        try {
            if (restored) g_MatrixMap->RestoreGeneratedTextures();
            form->Draw();
        } catch (...) {
            try { Matrix::Render::endFrame(); } catch (...) {}
            throw;
        }
        Matrix::Render::endFrame();
        pointerMoved = false;
        drawn = true;
        fps++;
        g_DrawFPS = int(fps.count());
    }
};

namespace {
std::optional<MatrixSession> active;

bool valid(MatrixSession* session, const Call& call, MatrixError* error) noexcept {
    if (call.acquired && active && session == &*active) return true;
    report(error, "Inactive or busy planetary battle");
    return false;
}
}

namespace Matrix::Host {
bool edgeScroll() noexcept { return active && active->edgeScroll; }
bool pilotAction(EKeyAction action) noexcept {
    if (!active) return false;
    constexpr float deadZone = .3f;
    switch (action) {
    case KA_UNIT_FORWARD: return active->drive.y > deadZone;
    case KA_UNIT_BACKWARD: return active->drive.y < -deadZone;
    case KA_UNIT_LEFT: return active->drive.x < -deadZone;
    case KA_UNIT_RIGHT: return active->drive.x > deadZone;
    default: return false;
    }
}
bool supportsCursor() noexcept { return active && active->cursor; }
bool setCursor(const MatrixCursorSheet* sheet, int frame) noexcept {
    return supportsCursor() && active->cursor(sheet, frame);
}
void warpPointer(int x, int y) noexcept {
    if (active && active->warp) active->warp(x, y);
}
void screenshot() noexcept {
    if (active && active->screenshot) active->screenshot();
}
bool copyScreenPixels(void* rgba, int width, int height, int pitch) noexcept {
    return active && active->copyScreen && active->copyScreen(rgba, width, height, pitch);
}
}

MatrixSession* MATRIX_ENTRY matrix_session_begin(const MatrixLaunch* launch, MatrixError* error) noexcept {
    Call call;
    if (!call.acquired || active) {
        report(error, "A planetary battle is already active");
        return nullptr;
    }
    try {
        validate(launch);
        active.emplace(*launch);
        active->start(*launch);
        return &*active;
    } catch (...) {
        reportException(error);
        if (active) active->close();
        active.reset();
        return nullptr;
    }
}

int MATRIX_ENTRY matrix_session_step(MatrixSession* session, int elapsedMs, int allowEdgeScroll,
                                     const MatrixEvent* events, int count, MatrixError* error) noexcept {
    Call call;
    if (!valid(session, call, error)) return MatrixFailure;
    try {
        if (session->failed) throw std::runtime_error("Battle failed previously");
        return session->step(elapsedMs, allowEdgeScroll, events, count);
    } catch (...) {
        session->failed = true;
        reportException(error);
        return MatrixFailure;
    }
}

int MATRIX_ENTRY matrix_session_draw(MatrixSession* session, const MatrixRenderTarget* target, MatrixError* error) noexcept {
    Call call;
    if (!valid(session, call, error)) return MatrixFailure;
    try {
        if (!target || session->failed) throw std::runtime_error("Cannot draw planetary battle");
        session->draw(*target);
        return 0;
    } catch (...) {
        session->failed = true;
        reportException(error);
        return MatrixFailure;
    }
}

int MATRIX_ENTRY matrix_session_end(MatrixSession* session, SRobotGameState* stats, MatrixError* error) noexcept {
    Call call;
    if (!valid(session, call, error)) return MatrixFailure;
    bool ok = true;
    if (stats) {
        *stats = {};
        try { if (!session->failed) CGame::SaveResult(stats); }
        catch (...) { reportException(error); ok = false; }
    }
    if (!session->close() && ok) {
        report(error, "Error releasing planetary battle resources");
        ok = false;
    }
    active.reset();
    return ok ? 0 : MatrixFailure;
}
