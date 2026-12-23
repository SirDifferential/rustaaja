#!/bin/sh
set -eu
cd "$(dirname -- "$0")"
export RUSTAAJA_BUILD_DIR="${RUSTAAJA_BUILD_DIR:-target/tests}"

echo "Running Rust unit, integration and documentation tests"
cargo test --workspace --locked --no-fail-fast --target-dir "$RUSTAAJA_BUILD_DIR/cargo"

echo "Building the CLI, GUI, tests and Linux package"
./build.sh "$@" -DBUILD_TESTING=ON

echo "Running Qt integration and package tests"
QT_QPA_PLATFORM="${QT_QPA_PLATFORM:-offscreen}" \
    ctest --test-dir "$RUSTAAJA_BUILD_DIR" --output-on-failure --no-tests=error
