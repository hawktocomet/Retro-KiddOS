#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
binary="$(mktemp)"
trap 'rm -f "$binary"' EXIT
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror "$script_dir/system_control_overlay_test.cpp" -o "$binary"
"$binary"
echo "PASS: system control overlay state and MPV card rendering"
