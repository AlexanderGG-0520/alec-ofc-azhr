# Experimental MSAA backport

Backport upstream [#2053](https://github.com/azahar-emu/azahar/pull/2053)
and [#2779](https://github.com/azahar-emu/azahar/pull/2779) in one PR.
Keep the official 2127 experimental configuration policy: off by default,
GUI MSAA options hidden. With the emulator stopped, set antialiasing in
the Renderer group (0=off, 1=2x, 2=4x, 3=8x, 4=16x); Qt's default flag
must be false to use an explicit value. Restart to apply. Android reads
the global INI value; no Android or libretro UI exposed.

Includes multisampled surface storage, resolve/reinterpretation shaders,
OpenGL/Vulkan render pass and pipeline integration, sample-aware cache
matching, pipeline disk cache version update, and upstream Vulkan
capability fallback. Adapt texture recycling to the existing fork's
resource tick API, retain layered-rendering checks, and correct GL
custom-texture allocation argument order. Gate requested counts on GL
entry points/texture limits and Vulkan features/global sample count masks;
single-sample mode remains the default. This is not exhaustive per-format
or per-driver capability detection. Real GPU validation is required;
driver-specific issues, custom textures, render target transitions and
resource lifetimes under resizing are not proven correct.

A mapping regression test is registered. No local full build, shader
compilation or runtime GPU test was executed. Keep experimental, test
normal single-sample mode and all requested sample counts on supported
devices before release. No intentional Level256, 3GX or CPU changes.
AI-assisted integration.
