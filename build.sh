#!/bin/sh
set -eu
cd "$(dirname -- "$0")"
cmake -S . -B target/build -G Ninja -DCMAKE_BUILD_TYPE=Release "$@"
cmake --build target/build --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-3}"
