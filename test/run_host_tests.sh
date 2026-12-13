#!/usr/bin/env bash
# Builds and runs the host-side tests in test/host/*_test.cpp on this computer (no Arduino needed).
# Each test #includes the real sketch or library code; test/host/stubs stands in for FastLED and
# the Arduino core, and is found before the real FastLED.
#
# Usage: test/run_host_tests.sh [name ...]    e.g. conways_game_of_life (default: all tests)
set -euo pipefail

TEST_DIR="$(cd "$(dirname "$0")" && pwd)"
REPO="$(cd "$TEST_DIR/.." && pwd)"
HOST="$TEST_DIR/host"
BUILD="$TEST_DIR/.build/host"
CXX="${CXX:-c++}"
mkdir -p "$BUILD"

includes=(-I"$HOST/stubs" -I"$HOST" -I"$REPO")
for lib in "$REPO"/libraries/*/; do
    [ "$(basename "$lib")" = FastLED ] || includes+=(-I"$lib")
done

if [ $# -gt 0 ]; then
    tests=()
    for name in "$@"; do tests+=("$HOST/${name%_test}_test.cpp"); done
else
    tests=("$HOST"/*_test.cpp)
fi

failed=0
for src in "${tests[@]}"; do
    name="$(basename "$src" .cpp)"
    echo "== $name"
    if "$CXX" -std=c++17 -O2 -Wall -Wextra "${includes[@]}" "$src" -o "$BUILD/$name" && "$BUILD/$name"; then
        :
    else
        failed=1
    fi
    echo
done
exit $failed
