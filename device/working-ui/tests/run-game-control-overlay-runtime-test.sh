#!/usr/bin/env bash
set -euo pipefail
test_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
binary="$(mktemp)"
trap 'rm -f "$binary"' EXIT
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror \
  "$test_dir/game_control_overlay_runtime_test.cpp" -o "$binary"
"$binary"
