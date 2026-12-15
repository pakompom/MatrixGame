// MatrixGame - SR2 Planetary battles engine
// Licensed under GPLv2 or any later version; see LICENSE.
#include "Runtime.hpp"
#include "Input.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <exception>
#include <utility>

namespace {
struct Output {
    Matrix::SDL2::Cursors cursors;
    bool capture = false;

    static int cursor(void* self, const MatrixCursorSheet* sheet, int frame) noexcept {
        try { return static_cast<Output*>(self)->cursors.set(sheet, frame); }
        catch (...) { return 0; } // fall back to the in-game cursor
    }
    static void screenshot(void* self) { static_cast<Output*>(self)->capture = true; }
};

int run(MatrixSession* session, const MatrixPlatform& app, const MatrixBattleSettings& settings,
        MatrixViewport& view, Output& output, MatrixError* error) {
    const auto rate = app.rate && app.rate <= 120 ? app.rate : 60u;
    std::uint32_t fraction = 0;
    auto last = SDL_GetTicks64(), next = last;
    bool focused = true, pointer = false;
    std::array<MatrixEvent, 64> events{};
    int n = 0;
    const auto translate = [&](const SDL_Event& raw) {
        if (raw.type == SDL_WINDOWEVENT) {
            if (app.mobile || (!pointer && !app.nativeCursor)) return;
            if (raw.window.event == SDL_WINDOWEVENT_ENTER) output.cursors.reapply();
        }
        if (!Matrix::SDL2::translate(raw, view, settings.m_ResolutionX, settings.m_ResolutionY, events[n])) return;
        const auto kind = events[n++].kind;
        if (kind == MatrixMotion || kind == MatrixButtonDown) pointer = true;
        if (kind == MatrixFingerDown) pointer = false;
    };
    if (app.nativeCursor && SDL_GetMouseFocus()) {
        SDL_Event start{};
        start.type = SDL_MOUSEMOTION;
        SDL_GetMouseState(&start.motion.x, &start.motion.y);
        translate(start);
    }
    for (;;) {
        while (n < int(events.size())) {
            SDL_Event event;
            const int status = app.poll(&event);
            if (status == PollEmpty) break;
            switch (status) {
            case PollEvent: if (focused) translate(event); break;
            case PollCancel: events[n++] = {MatrixCancel}; break;
            case PollSuspend:
            case PollResume:
                focused = status == PollResume;
                if (focused) output.cursors.reapply();
                events[n++] = {MatrixFocus, int(focused)};
                break;
            case PollClose: return 0;
            default: return MatrixFailure;
            }
        }
        const auto now = SDL_GetTicks64();
        if (focused && now < next && n < int(events.size())) {
            app.wait(std::uint32_t(next - now));
            continue;
        }
        const bool scroll = pointer && !app.mobile && SDL_GetMouseFocus();
        const int result = matrix_session_step(session, int(std::min<Uint64>(now - last, 100)),
                                               scroll, events.data(), n, error);
        last = now;
        n = 0;
        if (result != MatrixRunning) return result;
        if (!focused) {
            app.wait(100);
            next = SDL_GetTicks64();
            continue;
        }
        if (now < next) continue;
        fraction += 1000;
        next = std::max(now, next + fraction / rate);
        fraction %= rate;
        const auto* target = app.acquire(&view);
        if (!target || matrix_session_draw(session, target, error) < 0 ||
            !app.present(std::exchange(output.capture, false))) return MatrixFailure;
    }
}
}

int MATRIX_ENTRY matrix_run(const MatrixLaunch* launch, const MatrixPlatform* app,
                            SRobotGameState* stats, MatrixError* error) noexcept {
    if (stats) *stats = {};
    if (error) *error = {};
    if (!app || app->size != sizeof(MatrixPlatform) || !app->poll || !app->wait || !app->acquire || !app->present) {
        if (error) std::snprintf(error->message, sizeof(error->message), "Invalid SDL platform interface");
        return MatrixFailure;
    }
    MatrixViewport view{};
    Output output;
    MatrixOutput sinks{app->acquire(&view), &output, Output::screenshot, app->nativeCursor ? Output::cursor : nullptr};
    if (!sinks.target) return MatrixFailure;
    auto* session = matrix_session_begin(launch, &sinks, error);
    if (!session) return MatrixFailure;
    int result = MatrixFailure;
    try {
        result = run(session, *app, *launch->settings, view, output, error);
    } catch (const std::exception& e) {
        if (error) std::snprintf(error->message, sizeof(error->message), "%s", e.what());
    } catch (...) {
        if (error) std::snprintf(error->message, sizeof(error->message), "Battle runtime failed");
    }
    // A shutdown warning may accompany a valid outcome. Never replace a
    // previous error or convert a decided battle to a recoverable failure.
    if (result < 0) matrix_session_end(session, nullptr, nullptr);
    else matrix_session_end(session, stats, error);
    return result;
}
