// MatrixGame - SR2 Planetary battles engine
// Licensed under GPLv2 or any later version; see LICENSE.
#pragma once

#include "MatrixGameDll.hpp"
#include "HostServices.hpp"

struct MatrixSession;
struct MatrixRenderTarget;

// Host-driven interface. All calls and callbacks run on the game thread.
// One session owns the engine globals, including during startup and teardown.
// The synchronous start call borrows strings and copies the callback table.
// Native paths are UTF-8. Game strings and text callbacks are UTF-16.
constexpr std::uint32_t MatrixSessionVersion = 1;
struct MatrixLaunch {
    std::uint32_t version, size, settingsSize, seed;
    const char* dataRoot;
    const char* writeRoot;
    const RobotChar *map, *language, *briefing, *victory, *defeat, *planet;
    const SRobotsSettings* settings;
    const SMGDRangersInterface* callbacks;
    const MatrixRenderTarget* target;
    void (MATRIX_ENTRY *warp)(int x, int y);
    void (MATRIX_ENTRY *screenshot)();
    int (MATRIX_ENTRY *copyScreen)(void* rgba, int width, int height, int pitch);
    // Optional. Pass a sheet to install native cursors, null to animate the
    // current one. Frame -1 hides it. Return zero to use the software cursor.
    int (MATRIX_ENTRY *cursor)(const MatrixCursorSheet* sheet, int frame);
};

struct MatrixError {
    char message[1024]; // UTF-8, zero terminated
};

enum MatrixEventKind : std::int32_t {
    MatrixKeyDown, MatrixKeyUp, MatrixMotion, MatrixButtonDown, MatrixButtonUp,
    MatrixButtonDouble, MatrixWheel, MatrixFocus, MatrixClose, MatrixPan, MatrixPanEnd
};
struct MatrixEvent {
    MatrixEventKind kind;
    int code; // original key/button identifier, or nonzero for gained focus
    int x, y; // battle pixels
    float dx, dy; // pan in battle pixels, or signed wheel ticks in dy
};
static_assert(sizeof(MatrixEvent) == 24);
static_assert(sizeof(MatrixLaunch) == 16 + 15 * sizeof(void*));

// A negative result indicates failure. On error the caller still owns a
// successfully created session and must end it before starting another.
constexpr int MatrixFailure = -1;
constexpr int MatrixRunning = 5;
extern "C" {
MATRIX_EXPORT MatrixSession* MATRIX_ENTRY matrix_session_begin(const MatrixLaunch* launch, MatrixError* error) noexcept;
// Returns MatrixRunning or the original 0..4 result. Pass unscaled elapsed
// milliseconds. Paused time is discarded and 4x mode is applied internally.
MATRIX_EXPORT int MATRIX_ENTRY matrix_session_step(MatrixSession* session, int elapsedMs, int allowEdgeScroll,
                                     const MatrixEvent* events, int count, MatrixError* error) noexcept;
MATRIX_EXPORT int MATRIX_ENTRY matrix_session_draw(MatrixSession* session, const MatrixRenderTarget* target, MatrixError* error) noexcept;
// Copies the signed battle duration and five counters before releasing the map.
// Returns zero on success or MatrixFailure on shutdown error.
MATRIX_EXPORT int MATRIX_ENTRY matrix_session_end(MatrixSession* session, SRobotGameState* stats, MatrixError* error) noexcept;
}
