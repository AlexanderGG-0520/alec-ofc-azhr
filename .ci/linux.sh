#!/bin/bash -ex

if [[ "$TARGET" == "appimage"* ]] || [[ "$TARGET" == "clang"* ]]; then
    # Compile the AppImage we distribute with Clang.
    export EXTRA_CMAKE_FLAGS=(-DCMAKE_CXX_COMPILER=clang++
                              -DCMAKE_C_COMPILER=clang
                              -DCMAKE_LINKER=/etc/bin/ld.lld
                              -DENABLE_ROOM_STANDALONE=OFF)
    if [[ "$TARGET" == "appimage"* ]]; then
        # Both distributed variants use the same pinned Qt SDK.
        YW_QT_SDK_PREFIX="$(bash .ci/install-appimage-qt.sh)"
        export YW_QT_SDK_PREFIX
        EXTRA_CMAKE_FLAGS+=(-DUSE_SYSTEM_QT=ON
                            "-DCMAKE_PREFIX_PATH=$YW_QT_SDK_PREFIX"
                            "-DQt6_DIR=$YW_QT_SDK_PREFIX/lib/cmake/Qt6"
                            "-DQT_HOST_PATH=$YW_QT_SDK_PREFIX"
                            "-DQT_TARGET_PATH=$YW_QT_SDK_PREFIX")
        if [[ "$TARGET" == "appimage-wayland" ]]; then
            export EXTRA_PLATFORM_PLUGINS="libqwayland.so"
            unset EXTRA_QT_MODULES
        fi
    fi
else
    # For the linux-fresh verification target, verify compilation without PCH as well.
    export EXTRA_CMAKE_FLAGS=(-DCITRA_USE_PRECOMPILED_HEADERS=OFF)
fi

if [[ "${GITHUB_REF_TYPE:-}" == "tag" || ( "${GITHUB_REF_TYPE:-}" == "branch" && "${GITHUB_REF_NAME:-}" =~ ^release/yw-v[0-9]+\.[0-9]+\.[0-9]+$ ) ]]; then
    export EXTRA_CMAKE_FLAGS=("${EXTRA_CMAKE_FLAGS[@]}" -DENABLE_QT_UPDATE_CHECKER=ON)
fi

mkdir build && cd build
cmake .. -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_COMPILER_LAUNCHER=ccache \
    -DCMAKE_CXX_COMPILER_LAUNCHER=ccache \
    -DENABLE_ROOM_STANDALONE=OFF \
    -DENABLE_DISCORD_RPC=ON \
    "${EXTRA_CMAKE_FLAGS[@]}"
if [[ "$TARGET" == "appimage"* ]]; then
    for component in Core Gui Widgets OpenGLWidgets Multimedia; do
        grep -Fx "Qt6${component}_DIR:PATH=$YW_QT_SDK_PREFIX/lib/cmake/Qt6${component}" CMakeCache.txt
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
