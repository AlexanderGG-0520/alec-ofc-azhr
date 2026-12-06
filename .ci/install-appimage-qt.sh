#!/usr/bin/env bash
# Print only the SDK prefix to stdout; setup diagnostics go to stderr.
set -euo pipefail
version=6.12.1
root="$PWD/.qt-sdk"
qmake="$(find "$root/$version" -path '*/bin/qmake' -type f -print -quit 2>/dev/null || true)"
if [[ -z "$qmake" ]]; then
    python3 -m pip install --target "$PWD/.aqt" aqtinstall >&2
    PYTHONPATH="$PWD/.aqt" python3 -m aqt -c CMakeModules/aqt_config.ini install-qt \
        --outputdir "$root" linux desktop "$version" linux_gcc_64 -m qtmultimedia >&2
    qmake="$(find "$root/$version" -path '*/bin/qmake' -type f -print -quit)"
fi
test -n "$qmake"
test "$("$qmake" -query QT_VERSION)" = "$version"
prefix="$(dirname "$(dirname "$qmake")")"
test -f "$prefix/lib/cmake/Qt6/Qt6Config.cmake"
test -f "$prefix/plugins/platforms/libqxcb.so"
test -f "$prefix/plugins/platforms/libqwayland.so"
test -f "$prefix/plugins/wayland-graphics-integration-client/libqt-plugin-wayland-egl.so"
printf '%s\n' "$prefix"
