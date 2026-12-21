# Sokol graphics

The shared graphics backend is based on the
[sokol_gfx.h](https://github.com/floooh/sokol/tree/6658226af31cb10cc5857b188a10925a30409350)
header under the included zlib license. The embedding application provides the
implementation, device and presentation surface. Only one translation unit per
application defines `SOKOL_IMPL`.

The local `SG_PIXELFORMAT_RGB565` addition keeps the host's 16-bit artwork
in native texture storage. Check sampling and filtering support before use.
Preserve the changes listed at the top of the header when updating Sokol.
Rebuild both the host and the engine together.

Shaders are generated with
[sokol-shdc](https://github.com/floooh/sokol-tools-bin/tree/4f5b2796806875dcf0a5a5dfa9f9dab462726a5e).
Keep the generated headers beside their GLSL sources so cross builds need no
host shader toolchain. Generate source for each platform with
`--no-log-cmdline -l glsl410:glsl300es:hlsl5:metal_macos:metal_ios:metal_sim`.
