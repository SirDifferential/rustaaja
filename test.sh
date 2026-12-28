#!/bin/sh
set -eu
cd "$(dirname -- "$0")"
export RUSTAAJA_BUILD_DIR="${RUSTAAJA_BUILD_DIR:-target/tests}"

echo "Building the CLI, GUI, tests and Linux package"
./build.sh "$@" -DBUILD_TESTING=ON

echo "Running Rust unit, integration and documentation tests"
cmake --build "$RUSTAAJA_BUILD_DIR" --target rust-tests

echo "Running Qt integration and package tests"
QT_QPA_PLATFORM="${QT_QPA_PLATFORM:-offscreen}" \
    ctest --test-dir "$RUSTAAJA_BUILD_DIR" --output-on-failure --no-tests=error
