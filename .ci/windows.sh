#!/bin/bash -ex

mkdir build && cd build

EXTRA_CMAKE_FLAGS=()
if [[ "${GITHUB_REF_TYPE:-}" == "tag" || ( "${GITHUB_REF_TYPE:-}" == "branch" && "${GITHUB_REF_NAME:-}" =~ ^release/yw-v[0-9]+\.[0-9]+\.[0-9]+$ ) ]]; then
    EXTRA_CMAKE_FLAGS+=(-DENABLE_QT_UPDATE_CHECKER=ON)
fi

cmake .. -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_COMPILER_LAUNCHER=ccache \
    -DCMAKE_CXX_COMPILER_LAUNCHER=ccache \
    -DENABLE_DISCORD_RPC=ON \
	"${EXTRA_CMAKE_FLAGS[@]}"
ninja
ninja bundle
strip -s bundle/*.exe

ccache -s -v

# A release candidate must not silently pass with failing tests.
ctest -VV -C Release --no-tests=error
