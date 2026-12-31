#!/usr/bin/env bash
set -euo pipefail

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
tmp_dir="$(mktemp -d)"
trap 'rm -rf "$tmp_dir"' EXIT

"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror \
    $(pkg-config --cflags sdl2) \
    "$script_dir/joystick_hotplug_test.cpp" \
    $(pkg-config --libs sdl2) \
    -o "$tmp_dir/joystick-hotplug-test"
SDL_VIDEODRIVER=dummy "$tmp_dir/joystick-hotplug-test"
