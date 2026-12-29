#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
OUTPUT="$(mktemp /tmp/kiddos-game-sram-compatibility.XXXXXX)"
trap 'rm -f "$OUTPUT"' EXIT
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror \
    "$SCRIPT_DIR/game_sram_compatibility_test.cpp" \
    "$SCRIPT_DIR/../services/GameLaunchProfile.cpp" \
    -o "$OUTPUT"
"$OUTPUT"
echo "Game SRAM compatibility tests passed"
