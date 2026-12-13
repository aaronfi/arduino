#!/usr/bin/env bash
# Runs the host-side tests, then compiles every sketch for the Mega.
set -uo pipefail

TEST_DIR="$(cd "$(dirname "$0")" && pwd)"
"$TEST_DIR/run_host_tests.sh"; host=$?
"$TEST_DIR/compile_sketches.sh"; sketches=$?
exit $((host || sketches))
