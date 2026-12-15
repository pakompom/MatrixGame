# Native port

The portable `MatrixHosted` engine runs inside SpaceRangersHD_FPC. Its
`MatrixGame/Hosted` CMake subdirectory builds a static library with the
embedding toolchain. The legacy Windows target retains its D3D9 entry points.

## Hosted sessions

`MatrixGame/Hosted/Session.hpp` declares the C entry points. The host supplies
the Sokol implementation and owns presentation. Both sides include the same
header from `ThirdParty/sokol`. Keep callbacks and the device alive until the
session has ended.

1. Call `matrix_session_begin` with the game and writable roots, map, settings,
   host callbacks and initial render target. Only one session may be active.
2. Feed events and unscaled elapsed milliseconds to `matrix_session_step`.
   While it returns `MatrixRunning`, draw with `matrix_session_draw` and
   present the frame in the host. A device replacement requires a new target
   generation.
3. Call `matrix_session_end` once for every successful begin, including after
   a failed step or draw. It returns the signed battle duration and counters
   through the statistics pointer.

The [hosted build](../README.md#build-and-test-the-engine-separately) enables
headless renderer and real-map tests. The presets below also exercise the
portable foundations and SDL3 window harness.

## Native tests

Configure, build, and test with CMake 3.24+, Ninja, and a C++20 compiler:

```
cmake --preset native-debug
cmake --build --preset native-debug
ctest --preset native-debug
```

`native-release` and `native-sanitize` provide equivalent release and ASan/UBSan
builds. Sanitizers require Clang or GCC. Build directories never contain source
changes. Set `MATRIXGAME_ASSET_ROOT` to a separate game installation to enable
the map tests. Keep assets outside version control and read-only during tests.
The presets require development packages for zlib, libpng, libjpeg and SDL3.
Windows builders can fetch pinned zlib and libpng releases with
`MATRIXGAME_FETCH_DEPS=ON` (the Windows default).

On the tested macOS system, Apple Clang 21's ASan fails to unregister globals
when a dylib unloads, then reports an ODR violation on reloading it. A two-line
plugin containing one integer reproduces this independently of the game.
Upstream LLVM 23 passes the same test. To run the complete sanitizer suite using
Homebrew LLVM, without replacing the default build:

```
cmake --preset native-sanitize -B build/native-sanitize-llvm -DCMAKE_OSX_SYSROOT=macosx -DCMAKE_C_COMPILER="$(brew --prefix llvm)/bin/clang" -DCMAKE_CXX_COMPILER="$(brew --prefix llvm)/bin/clang++"
cmake --build build/native-sanitize-llvm
ctest --test-dir build/native-sanitize-llvm --output-on-failure
```

ODR checks remain enabled. This compiler issue does not affect Release loading.

The game-facing `CFile` now uses the native file layer and the portable package
reader on every platform. `CFile::SetDataRoot` and `SetWriteRoot` separate installed
resources from writable output without changing the host's working directory.
Loose files override packages. Extensions are tried in the supplied order;
ASCII case and legacy backslashes are accepted. Package streams retain ownership
of their package after the mount list is released.

`Base::FileEnvironment` owns roots and package mounts for a run. It activates
only after every package opens successfully and restores the previous environment
on destruction, including exception unwinding. It does not create directories.
The legacy `CFile` context is confined to the game thread; this is lifetime
isolation, not support for concurrent game instances. The configuration and
window harnesses use the same scope and leave the caller's roots unchanged.
Both Windows entry paths now own that scope too: the executable resolves assets
beside itself; the legacy DLL captures its host's current directory on each run.
Neither changes the process directory. Relative output goes to the writable
user data directory, while existing absolute cache/screenshot paths still work.

Writable game directories resolve without changing the host's working directory.
macOS uses `~/Library/Application Support/SpaceRangersHD` and
`~/Library/Caches/SpaceRangersHD`; Linux uses the XDG data/cache locations.
Windows retains `Documents/SpaceRangersHD` and its `Cache` subdirectory.

Logging performs no file IO at library load. Game startup explicitly opens
`Logs/MatrixGame.log` under the writable data directory and closes it on exit.
Unwritable destinations, formatting errors, and stream exceptions do not escape
into the game or host. Records use UTC and serialize concurrent writes.
Legacy history, sound, cache, D3D, and logic dumps also use the active writable
root. They create no output without a run's resource scope and safely tolerate
missing/unwritable destinations. Debug history uses typed records and handles
circular-buffer wraparound while scopes unwind.

To inspect a real package without extracting or modifying it:

```
build/native-debug/tools/MatrixInspectAssets /path/to/game/DATA/robots.pkg --verify
```

The package reader validates fixed 158-byte directory records and decodes ZL02
blocks with bounded reads, explicit little-endian values, and zlib's native length
type. It does not serialize runtime pointers. `MATRIXGAME_ASSET_ROOT` additionally
enables this full-package integration check in CTest.

`--verify-storage` also parses and round-trips every embedded STRG map/model
container. Runtime storage arrays are aligned and independently owned; their
serialized UTF-16 strings and packed allocation tables retain the original format.
Storage loads are transactional and reject truncated or invalid payloads.

`--verify-images` decodes every embedded PNG through the same `CBitmap` used by
the game. Image I/O is independent of DirectX: PNG errors stay inside libpng's
error boundary, row pitches and transparency are preserved, and decoding does
not apply implicit gamma correction. BMP and DDS headers use fixed on-disk
fields, not native Windows structures. Windows GDI helpers remain Windows-only.

The native map harness compiles the game's actual navigation serialization code,
with its optional debug drawing disabled. It reads every map in a package and
round-trips the zone, road, placement, and region graph without a window:

```
build/native-debug/tools/map_inspector/MatrixInspectMaps /path/to/game/DATA/robots.pkg
```

Navigation loads check counts and references, decode points and rectangles
field by field, and release partial state on failure. Repeated loads into the
same object are tested. The heap retains allocation sizes, alignment, and the
zero-filled growth expected by navigation arrays on every platform.

The game's resource startup is shared with a native configuration harness. It
loads compiled `robots.dat`, applies the existing override rule, and falls back
to text data/interface files when compiled data is absent. A corrupt compiled
file reports an error. Restore rejects missing columns and cyclic block links.

```
build/native-debug/tools/MatrixInspectConfig /path/to/game Rus
```

This loads and releases the actual game and interface configuration twice,
checks required startup blocks, and verifies that the host directory is unchanged.
The harness does not initialize a window, audio, or a graphics device.

## Native windows and input

The native presets enable `MATRIXGAME_BUILD_WINDOWING`, which requires an
installed SDL3 3.2+ CMake package. Set that option to `OFF` for resource-only
builds. The original Windows/D3D9 build does not acquire an SDL dependency.

`MatrixWindow` creates standalone windows, borrows host SDL windows, and wraps
native Cocoa/Win32/X11 windows. Wayland hosts can lend an SDL window; directly
wrapping an arbitrary Wayland surface is not implemented. Native handles and
window/drawable dimensions remain available for later renderer integration.

`MatrixFormEvents` connects those events to the existing `CForm` interface.
It converts pointer coordinates to drawable pixels and accumulates fractional
scroll steps before calling the game's wheel handler. Close/resize and Unicode
text/composition events remain with the owner; the legacy form has no handlers
for those event types. The window harness uses the real form registry and frame
clock, with a diagnostic form that does not render.

Creation, event translation, and destruction belong on the main thread. A host
window must outlive its wrapper. The host forwards events to `Window::translate`;
the library does not install filters or consume the process event queue. It
balances its SDL subsystem reference, restores changed input modes on detach,
and never destroys a borrowed native window. A close event is a request for the
owner to handle. See SDL's [window wrapping API](https://wiki.libsdl.org/SDL3/SDL_CreateWindowWithProperties).

Input uses the original numeric binding identifiers without Windows headers.
Held modifiers are combined correctly, focus loss clears held keys/buttons,
wheel deltas retain fractional steps, and committed UTF-8 text is separate from
key presses. Logical window coordinates and drawable pixels are distinct.

On macOS, this harness opens a real Cocoa window without creating a renderer:

```
build/native-debug/tools/MatrixWindowHarness.app/Contents/MacOS/MatrixWindowHarness --game-root /path/to/game
```

`--smoke` closes it automatically after startup. GUI tests are labelled `gui` and
need a graphical session/WindowServer access. `ctest --preset native-debug -LE gui`
runs only tests that do not need a display. The native tests cover repeated
creation/destruction, borrowed NSWindow view/delegate preservation, and loading
and unloading a test dylib without consuming its host's queued events.

## Sound

`MatrixAudio` owns the sound catalog, the original 16-channel limit, named sound
layers, attenuation/panning, position buckets, and ambient timers independently
of D3D and map globals. The Windows `CSound` facade forwards camera coordinates
and game time to this shared implementation. The original host sound callbacks
still provide playback; their table layout is unchanged and paths cross it as
UTF-16. Resource keys such as `Sound.ButtonClick` remain host-resolved keys.

The voice owner releases each host handle once, rejects incomplete callback
tables, preserves existing voices when creation fails, and prevents stale IDs
from stopping replacements. It fixes missing layer ownership, retains fractional
volume/pan endpoints, handles zero-duration fades, and resets timers per run.
The configuration inspector also validates all sound definitions and game
bindings. Native tests cover both sound policy and calls through a loaded dylib.
There is no standalone native audio-device backend yet; those tests are not an
audible playback test.

The library owns both original random streams. The game stream uses the
[MSVC CRT recurrence](https://github.com/huangqinjin/ucrt/blob/master/stdlib/rand.cpp)
with a [32767 maximum](https://learn.microsoft.com/en-us/cpp/c-runtime-library/reference/rand?view=msvc-170).
The range helpers preserve the fractional arguments used by particle effects,
water and other callers. A map seeds its separate 31-bit Park–Miller sequence
from one game draw, then discards its first result as in the original map
constructor. Additional effects draws cannot advance the map sequence.
Neither stream consumes the host libc state. Other simulation inputs, including
frame timing, can still affect whole-game behavior.

## Host ABI

`MatrixGame/src/MatrixGameDll.hpp` retains `GetRobotInterface` and the original
four-function table. Windows x86 retains its 56-byte settings layout and calling
conventions. Native 64-bit builds widen only pointer-bearing fields (graphics
objects, host sound tokens, text-image owners, and window/instance handles).
Settings are 64 bytes on 64-bit hosts. Hosts and libraries must have equal bitness.

All boundary strings remain UTF-16: `RobotChar` is Windows `wchar_t` or `char16_t`
on macOS/Linux. Game code uses native `std::wstring` internally and must convert
at the boundary on POSIX. No STL object or exception may cross the host interface.
The library does not install process-wide exception handlers in its host.

The production `Run` entry uses a tested boundary that rejects reentrant runs,
contains C++ exceptions, and executes cleanup on failure. It preserves the
existing `+100` error-result convention. Host callbacks must not throw across
their own ABI boundary. The D3D9 capability probe uses a temporary object and
does not overwrite graphics objects borrowed from the host.

The form registry and frame clock compile independently of rendering. Failed
form transitions do not leave an active dangling pointer. The monotonic frame
clock retains fractional milliseconds, drops paused time, and keeps the original
100 ms maximum step and four-times-speed mode.

`MatrixHostAbiFixture` is a separately named test plugin, not a game library. Its
host test loads/unloads the module, resolves the real entry-point name, invokes
the function table, and checks UTF-16 plus callbacks carrying high pointer bits.
The separate `MatrixHostedSessionTest` loads actual maps through the session API.

`MatrixResourceFixture` additionally exercises actual package/config startup in
a loaded module. Its host starts in an unrelated empty directory, retries after
failures at several startup stages, and loads/unloads the module twice. Optional
real-data validation uses the same test executable:

```
build/native-release/tests/MatrixResourceHostTest build/native-release/tests/libMatrixResourceFixture.dylib /path/to/game
```

Internal C++ symbols use hidden visibility; entry points export explicitly.

Windows retains the original game build by default, including the
`MATRIXGAME_BUILD_DLL` option and native D3D9. The `native-*` presets explicitly
disable that target so foundations can be tested without the DirectX SDK.

## Boundaries

- Keep native `wchar_t` and the platform C++ ABI. Never use `-fshort-wchar`.
- Decode serialized UTF-16 and little-endian integers explicitly. Pointers and
  native `long`/`size_t` must never determine a file format.
- Keep the legacy Windows x86 plugin ABI working. Test shared-library loading
  independently of graphics. Version an interface only where required.
- Keep platform services below game and renderer code. Do not implement a broad
  replacement `windows.h` or silently successful graphics stubs.
- Keep the legacy D3D9 entry points isolated from the hosted renderer and its
  host-owned graphics device.
