# Azahar 2127 FastInterp backport

Source: Azahar 2127.0.1, upstream PR [#2376](https://github.com/azahar-emu/azahar/pull/2376).
All 18 files under core/arm/fastinterp are imported from that release,
including its complete decoder, ARM64 helpers and ARM/Thumb/VFP handlers.

## Configuration

FastInterp is deliberately opt-in for this fork. Disable CPU JIT and enable
Use fast interpreter in desktop Debug settings or Android settings, then
restart emulation. Libretro has the corresponding core option. Dynarmic
remains the default; disabling both options selects DynCom. MSVC and other
unsupported compilers fall back to existing backends. A requested but
unavailable JIT retains the pre-existing DynCom fallback.

## Compatibility

Retain the fork's existing ARM_Interface, SVCContext, kernel SVC dispatch,
Luma/Level256 and 3GX code. FastInterp calls the shared SVCContext from both
ARM and Thumb handlers. Import upstream exclusive-monitor clearing at thread
switch. Qt settings remain global; Android keeps the fork's editing binding.
FastInterp does not implement the fork's optional plugin instruction trace,
and upstream reports non-single-instruction break accuracy. Do not assume
plugin/debugger behavior matches Dynarmic. Savestate interoperability and
real plugin/Level256 behavior need runtime verification.

## Validation

Added NZCV arithmetic/condition regression tests to the existing tests
target. No full local build, benchmark or runtime validation performed in
this editing environment. Verify GCC/Clang native builds, MSVC fallback,
Android/libretro, guest execution and the fork's existing regression tests
before enabling by default or releasing. AI-assisted integration.
