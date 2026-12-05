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
