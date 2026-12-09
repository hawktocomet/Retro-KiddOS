#!/usr/bin/env bash
set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
binary="$(mktemp)"
trap 'rm -f "$binary"' EXIT

${CXX:-g++} -std=c++17 -Wall -Wextra -Werror \
    "$script_dir/media_playback_gamepad_test.cpp" -o "$binary"
"$binary"
echo "PASS: evdev controls, presentation cycling, seek repeat isolation, and shared video overlay rendering"
