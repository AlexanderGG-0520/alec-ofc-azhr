#!/bin/bash -ex

if [[ "$TARGET" == "appimage"* ]] || [[ "$TARGET" == "clang"* ]]; then
    # Compile the AppImage we distribute with Clang.
    export EXTRA_CMAKE_FLAGS=(-DCMAKE_CXX_COMPILER=clang++
                              -DCMAKE_C_COMPILER=clang
                              -DCMAKE_LINKER=/etc/bin/ld.lld
                              -DENABLE_ROOM_STANDALONE=OFF)
    if [ "$TARGET" = "appimage-wayland" ]; then
        # Bundle required QT wayland libraries
        export EXTRA_QT_MODULES="waylandcompositor"
        export EXTRA_PLATFORM_PLUGINS="libqwayland-egl.so;libqwayland-generic.so"
    fi
else
    # For the linux-fresh verification target, verify compilation without PCH as well.
    export EXTRA_CMAKE_FLAGS=(-DCITRA_USE_PRECOMPILED_HEADERS=OFF)
fi

if [[ "${GITHUB_REF_TYPE:-}" == "tag" || ( "${GITHUB_REF_TYPE:-}" == "branch" && "${GITHUB_REF_NAME:-}" =~ ^release/yw-v[0-9]+\.[0-9]+\.[0-9]+$ ) ]]; then
    export EXTRA_CMAKE_FLAGS=("${EXTRA_CMAKE_FLAGS[@]}" -DENABLE_QT_UPDATE_CHECKER=ON)
fi

# Optional SDK for the isolated Qt comparison build. Normal builds retain
# the system Qt and existing distribution requirements.
if [[ -n "${YW_QT_SDK_PREFIX:-}" ]]; then
    test "$TARGET" = appimage-wayland
    test -f "$YW_QT_SDK_PREFIX/lib/cmake/Qt6/Qt6Config.cmake"
    test -f "$YW_QT_SDK_PREFIX/plugins/platforms/libqwayland.so"
    export EXTRA_PLATFORM_PLUGINS="libqwayland.so"
    unset EXTRA_QT_MODULES
    EXTRA_CMAKE_FLAGS+=(-DUSE_SYSTEM_QT=ON
                        "-DCMAKE_PREFIX_PATH=$YW_QT_SDK_PREFIX"
                        "-DQt6_DIR=$YW_QT_SDK_PREFIX/lib/cmake/Qt6"
                        "-DQT_HOST_PATH=$YW_QT_SDK_PREFIX"
                        "-DQT_TARGET_PATH=$YW_QT_SDK_PREFIX")
fi

mkdir build && cd build
cmake .. -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_COMPILER_LAUNCHER=ccache \
    -DCMAKE_CXX_COMPILER_LAUNCHER=ccache \
    -DENABLE_ROOM_STANDALONE=OFF \
    -DENABLE_DISCORD_RPC=ON \
    "${EXTRA_CMAKE_FLAGS[@]}"
if [[ -n "${YW_QT_SDK_PREFIX:-}" ]]; then
    grep -Fx "Qt6_DIR:PATH=$YW_QT_SDK_PREFIX/lib/cmake/Qt6" CMakeCache.txt ||
        grep -Fx "Qt6_DIR:UNINITIALIZED=$YW_QT_SDK_PREFIX/lib/cmake/Qt6" CMakeCache.txt
    grep -E '^Qt6(Core|Gui|Widgets|OpenGLWidgets|Multimedia)_DIR:' CMakeCache.txt
    # Reject any component found outside the selected SDK.
    for component in Core Gui Widgets OpenGLWidgets Multimedia; do
        grep -E "^Qt6${component}_DIR:[^=]+=$YW_QT_SDK_PREFIX/lib/cmake/Qt6${component}$" CMakeCache.txt
    done
fi
ninja
strip -s bin/Release/*

if [[ "$TARGET" == "appimage"* ]]; then
    ninja bundle
    # TODO: Our AppImage environment currently uses an older ccache version without the verbose flag.
    ccache -s
else
    ccache -s -v
fi

ctest -VV -C Release
