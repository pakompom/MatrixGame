# Native port

The portable foundations build on macOS, Linux, and Windows without DirectX.
The playable game still requires Windows/D3D9. No placeholder renderer is used.

Configure, build, and test with CMake 3.24+, Ninja, and a C++20 compiler:

```
cmake --preset native-debug
cmake --build --preset native-debug
ctest --preset native-debug
```

`native-release` and `native-sanitize` provide equivalent release and ASan/UBSan
builds. Sanitizers require Clang or GCC. Build directories never contain source
changes. `MATRIXGAME_ASSET_ROOT` points to a separately installed game's directory;
assets must not be committed or modified by tests.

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
- Preserve native D3D9 on Windows; introduce the portable renderer only after
  resource loading, lifetime, and library boundaries are tested.
