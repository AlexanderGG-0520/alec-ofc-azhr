# AppImage startup diagnostics

The fork publishes X11 and Wayland variants. A successful C++ build or CTest run
does not exercise the AppImage runtime, AppRun, or bundled Qt plugins.

CI now launches each release artifact on a clean X11 display using
`APPIMAGE_EXTRACT_AND_RUN=1` to avoid relying on FUSE in the runner. It uses a
temporary HOME and XDG directories, requires a visible Azahar/Citra window and
checks that the process stays alive. The Wayland variant is tested via XCB in
this initial smoke test; native Wayland, FUSE mounting, real GPU drivers and game
startup still require separate tests.

The Wayland build requests Qt modules via linuxdeploy-plugin-qt's documented
`EXTRA_QT_MODULES` variable. This corrects the previous `EXTRA_QT_PLUGINS`
spelling, but is not proof of the reported crash's root cause.

## Reproduce a startup crash locally

Close other Azahar instances. Use a temporary working directory with a
temporary HOME and XDG paths rather than existing NAND/SDMC. Capture terminal
output with `QT_DEBUG_PLUGINS=1`. Compare normal execution with
`APPIMAGE_EXTRACT_AND_RUN=1`, and XCB with native Wayland on the Wayland image.
If the process segfaults, capture the backtrace with `coredumpctl info`.
Do not share account secrets or keys from logs.

Reference: https://github.com/linuxdeploy/linuxdeploy-plugin-qt#environment-variables


## NVIDIA desktop Wayland OpenGL

Qt's Wayland EGL integration can report threaded OpenGL as unsupported on NVIDIA
desktops (QTBUG-95817), before Azahar tries creating its shared contexts.
The Qt frontend now automatically applies the process-local Qt compatibility
switch before QApplication when the requested/session platform is Wayland,
a desktop is identified, and the NVIDIA kernel driver is present.
This is a targeted workaround, not a driver fix; hybrid systems may match even
when the actual EGL vendor is different. The regular QPA selection, context
creation, sharing, make-current and GL version checks remain intact.
To opt out, set AZAHAR_DISABLE_WAYLAND_GL_WORKAROUND (any value), and unset
QT_OPENGL_NO_SANITY_CHECK if supplied externally. Qt interprets the latter by
presence, not its numeric value.
Do not force Qt shader cache disabling or OBS injection globally.

Runtime regression: on NVIDIA Wayland, start the new AppImage without the
manual Qt workaround or OBS injection, launch a game with OpenGL, resize and
switch layouts, stop/restart the game, then test Vulkan and XWayland.
The Xvfb smoke test does not exercise the NVIDIA-specific path.

## Linux startup preferences

Configuration > General > UI > Linux Qt Compatibility (Restart Required)
provides Automatic / Wayland / X11 (XWayland), Qt shader disk cache disable,
and an opt-out for the automatic NVIDIA Wayland OpenGL workaround.
Preferences are stored in the global UI section of qt-config.ini and read before
QApplication. Automatic and cache enabled are defaults. Explicit external
Qt environment variables are preserved; Qt's -platform CLI option takes
precedence over the configured platform. If a platform fails to start, use
`-platform xcb` where X11 is available, or edit the global configuration.
These settings do not alter the emulator's shader cache or OBS injection.
