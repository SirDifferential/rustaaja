#!/bin/sh
set -eu
cd "$(dirname -- "$0")"
build_dir=${RUSTAAJA_BUILD_DIR:-target/build}
cmake -S . -B "$build_dir" -G Ninja -DCMAKE_BUILD_TYPE=Release "$@"
cmake --build "$build_dir" --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-3}"
