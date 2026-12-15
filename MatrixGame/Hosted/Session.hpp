// MatrixGame - SR2 Planetary battles engine
// Licensed under GPLv2 or any later version; see LICENSE.
#pragma once

#include <MatrixPlatform/Battle.hpp>

struct MatrixSession;
struct MatrixRenderTarget;

// Tightly spaced square frames in a PNG atlas. The host borrows its pixels
// only while installing a new set of native cursor frames.
struct MatrixCursorSheet {
    const void* rgba;
    int pitch, size, columns, count, hotX, hotY;
};

// Host-driven interface. All calls and callbacks run on the game thread.
// One session owns the engine globals, including during startup and teardown.
// The synchronous start call borrows strings and copies the callback table.
// Native paths are UTF-8. Game strings and text callbacks are UTF-16.
constexpr std::uint32_t MatrixSessionVersion = 2;
struct MatrixLaunch {
    std::uint32_t version, size, settingsSize, seed;
    const char* dataRoot;
    const char* writeRoot;
    const RobotChar *map, *language, *briefing, *victory, *defeat, *planet;
    const MatrixBattleSettings* settings;
    const MatrixBattleServices* callbacks;
};
static_assert(sizeof(MatrixLaunch) == 16 + 10 * sizeof(void*));

// Per-run output sinks. A null cursor requests the in-game cursor.
struct MatrixOutput {
    const MatrixRenderTarget* target;
    void* context;
    void (*screenshot)(void*);
    int (*cursor)(void*, const MatrixCursorSheet* sheet, int frame);
};

struct MatrixError {
    char message[1024]; // UTF-8, zero terminated
};

enum MatrixEventKind : std::int32_t {
    MatrixKeyDown, MatrixKeyUp, MatrixMotion, MatrixButtonDown, MatrixButtonUp,
    MatrixButtonDouble, MatrixWheel, MatrixFocus, MatrixClose,
    MatrixFingerDown, MatrixFingerMove, MatrixFingerUp, MatrixCancel
};
struct MatrixEvent {
    MatrixEventKind kind;
    int code; // original key/button identifier, or nonzero for gained focus
    int x, y; // logical scene coordinates, including when rendering at higher density
    std::uint32_t timestamp; // original touch time in milliseconds, wraps at 32 bits
    float value; // logical units per dp for touch, signed ticks for the wheel
    std::int64_t device = 0, finger = 0;
};
static_assert(sizeof(MatrixEvent) == 40 && offsetof(MatrixEvent, device) == 24);

// The frame-driven interface is available to static hosts and the SDL
// runtime. Only the complete run crosses the shared-library boundary.
// A negative result indicates failure. On error the caller still owns a
// successfully created session and must end it before starting another.
constexpr int MatrixFailure = -1;
constexpr int MatrixRunning = 5;
extern "C" {
MatrixSession* MATRIX_ENTRY matrix_session_begin(const MatrixLaunch* launch, const MatrixOutput* output,
                                                 MatrixError* error) noexcept;
// Returns MatrixRunning or the original 0..4 result. Pass unscaled elapsed
// milliseconds. Paused time is discarded and 4x mode is applied internally.
int MATRIX_ENTRY matrix_session_step(MatrixSession* session, int elapsedMs, int allowEdgeScroll,
                                     const MatrixEvent* events, int count, MatrixError* error) noexcept;
int MATRIX_ENTRY matrix_session_draw(MatrixSession* session, const MatrixRenderTarget* target,
                                     MatrixError* error) noexcept;
// Copies the signed battle duration and five counters before releasing the map.
// Returns zero on success or MatrixFailure on shutdown error.
int MATRIX_ENTRY matrix_session_end(MatrixSession* session, SRobotGameState* stats, MatrixError* error) noexcept;
}
