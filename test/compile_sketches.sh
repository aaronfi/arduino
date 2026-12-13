#!/usr/bin/env bash
# Compiles sketches for the Arduino Mega 2560 against this repo's libraries/ folder and reports
# flash and RAM usage. "Global variables" is RAM used before any stack or heap; on the Mega's
# 8 KB, leave room for local variables (the compiler can't see those).
#
# Usage: test/compile_sketches.sh [sketch_dir ...]    (default: every top-level sketch)
#        FQBN=arduino:avr:uno test/compile_sketches.sh ...   to target a different board
set -euo pipefail

TEST_DIR="$(cd "$(dirname "$0")" && pwd)"
REPO="$(cd "$TEST_DIR/.." && pwd)"
CLI="$TEST_DIR/.toolchain/arduino-cli"
CONFIG="$TEST_DIR/.toolchain/arduino-cli.yaml"
FQBN="${FQBN:-arduino:avr:mega:cpu=atmega2560}"

[ -x "$CLI" ] && [ -f "$CONFIG" ] || "$TEST_DIR/setup_arduino_cli.sh"

if [ $# -gt 0 ]; then
    sketches=("$@")
else
    sketches=()
    for dir in "$REPO"/*/; do
        name="$(basename "$dir")"
        [ -f "$dir/$name.ino" ] && sketches+=("$name")
    done
fi

failed=0
for sketch in "${sketches[@]}"; do
    name="$(basename "$sketch")"
    log="$TEST_DIR/.build/sketches/$name.log"
    mkdir -p "$(dirname "$log")"
    if "$CLI" --config-file "$CONFIG" compile --fqbn "$FQBN" --warnings all \
            --libraries "$REPO/libraries" --build-path "$TEST_DIR/.build/sketches/$name" \
            "$REPO/$name" > "$log" 2>&1; then
        echo "ok    $name"
        grep -E "^(Sketch uses|Global variables)" "$log" | sed 's/^/      /'
        # Warnings from this repo's own code (FastLED and the Arduino core have plenty of their own).
        grep -E "warning:" "$log" | grep -v -e "/libraries/FastLED/" -e "/packages/arduino/" | sed 's/^/      /' || true
    else
        echo "FAIL  $name   (full log: $log)"
        grep -E "error" "$log" | head -20 | sed 's/^/      /'
        failed=1
    fi
done
exit $failed
