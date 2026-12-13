#!/usr/bin/env bash
# Installs a pinned arduino-cli and the Arduino AVR core into test/.toolchain, isolated from any
# Arduino IDE install: its own config, cores, and an empty user directory, so sketches are built
# only against this repo's libraries/ folder. Safe to re-run.
#
# Usage: test/setup_arduino_cli.sh
set -euo pipefail

ARDUINO_CLI_VERSION=1.6.0
AVR_CORE_VERSION=1.8.8

TEST_DIR="$(cd "$(dirname "$0")" && pwd)"
TOOLCHAIN="$TEST_DIR/.toolchain"
CLI="$TOOLCHAIN/arduino-cli"
CONFIG="$TOOLCHAIN/arduino-cli.yaml"

case "$(uname -s)-$(uname -m)" in
    Darwin-arm64)  PLATFORM=macOS_ARM64 ;;
    Darwin-x86_64) PLATFORM=macOS_64bit ;;
    Linux-x86_64)  PLATFORM=Linux_64bit ;;
    Linux-aarch64) PLATFORM=Linux_ARM64 ;;
    *) echo "Unsupported platform: $(uname -s) $(uname -m)" >&2; exit 1 ;;
esac

mkdir -p "$TOOLCHAIN"

if ! "$CLI" version 2>/dev/null | grep -q "Version: $ARDUINO_CLI_VERSION "; then
    echo "Downloading arduino-cli $ARDUINO_CLI_VERSION ($PLATFORM)..."
    curl -fsSL "https://downloads.arduino.cc/arduino-cli/arduino-cli_${ARDUINO_CLI_VERSION}_${PLATFORM}.tar.gz" \
        | tar xz -C "$TOOLCHAIN" arduino-cli
fi

cat > "$CONFIG" <<EOF
directories:
  data: $TOOLCHAIN/data
  downloads: $TOOLCHAIN/downloads
  user: $TOOLCHAIN/user
EOF

if ! "$CLI" --config-file "$CONFIG" core list 2>/dev/null | grep -q "^arduino:avr *$AVR_CORE_VERSION "; then
    echo "Installing arduino:avr@$AVR_CORE_VERSION..."
    "$CLI" --config-file "$CONFIG" core update-index
    "$CLI" --config-file "$CONFIG" core install "arduino:avr@$AVR_CORE_VERSION"
fi

"$CLI" version
