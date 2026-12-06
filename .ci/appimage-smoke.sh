#!/usr/bin/env bash
# Exercise the generated AppImage (including its launcher and bundled Qt),
# not just the pre-packaging executable. Run under xvfb-run on CI.
set -euo pipefail

image=$(realpath -- "${1:?usage: appimage-smoke.sh path/to/AppImage}")
test -s "$image"
chmod u+x "$image"
work=$(mktemp -d)
pid=
cleanup() {
    if [[ -n "$pid" ]]; then
        kill "$pid" 2>/dev/null || true
        wait "$pid" 2>/dev/null || true
    fi
    rm -rf -- "$work"
}
trap cleanup EXIT

mkdir -p "$work/home" "$work/data" "$work/config" "$work/cache" "$work/runtime"
chmod 700 "$work/runtime"
cd "$work"
# Test the contents of the final delivered artifact, not only the staging tree.
if [[ "$(basename "$image")" == *wayland* ]]; then
    "$image" --appimage-extract 'usr/plugins/platforms/libqwayland.so'
    "$image" --appimage-extract 'usr/plugins/wayland-graphics-integration-client/libqt-plugin-wayland-egl.so'
    test -s squashfs-root/usr/plugins/platforms/libqwayland.so
    test -s squashfs-root/usr/plugins/wayland-graphics-integration-client/libqt-plugin-wayland-egl.so
fi
export HOME="$work/home"
export XDG_DATA_HOME="$work/data" XDG_CONFIG_HOME="$work/config"
export XDG_CACHE_HOME="$work/cache" XDG_RUNTIME_DIR="$work/runtime"
export QT_QPA_PLATFORM=xcb QT_DEBUG_PLUGINS=1
export APPIMAGE_EXTRACT_AND_RUN=1
export LIBGL_ALWAYS_SOFTWARE=1

timeout --kill-after=5s 45s "$image" >"$work/startup.log" 2>&1 &
pid=$!
fail() {
    echo "::error::AppImage startup smoke test failed: $image ($1)"
    cat "$work/startup.log"
    exit 1
}

# A process surviving a timeout alone is not proof that a GUI initialized.
# Require a visible application window and a short stable period afterward.
for ((i=0; i<30; i++)); do
    kill -0 "$pid" 2>/dev/null || fail "exited before GUI appeared"
    if xdotool search --onlyvisible --name 'Azahar|Citra' >/dev/null 2>&1; then
        for ((j=0; j<5; j++)); do
            sleep 1
            kill -0 "$pid" 2>/dev/null || fail "exited after GUI appeared"
        done
        xdotool search --onlyvisible --name 'Azahar|Citra' >/dev/null 2>&1 ||
            fail "GUI disappeared"
        echo "AppImage GUI startup passed: $image"
        exit 0
    fi
    sleep 1
done
fail "no visible application window"
