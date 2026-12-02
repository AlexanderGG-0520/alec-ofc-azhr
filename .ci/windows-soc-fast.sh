#!/usr/bin/env bash
# Diagnostic builds only. Do not change the release toolchain or optimization policy.
set -euo pipefail
mkdir -p build
cd build

# LTO offers runtime performance benefits but increases link time. O2 still
# exercises optimized code without carrying release LTO objects into this cache.
time cmake .. -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_FLAGS_RELEASE="-O2 -DNDEBUG" \
    -DCMAKE_CXX_FLAGS_RELEASE="-O2 -DNDEBUG" \
    -DCMAKE_C_COMPILER_LAUNCHER=ccache \
    -DCMAKE_CXX_COMPILER_LAUNCHER=ccache \
    -DENABLE_DISCORD_RPC=ON \
    -DENABLE_QT_UPDATE_CHECKER=OFF \
    -DENABLE_LTO=OFF

time ninja
