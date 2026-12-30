#!/usr/bin/env bash
set -euo pipefail
SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(cd -- "$SCRIPT_DIR/.." && pwd)"
OUTPUT="$(mktemp /tmp/kiddos-game-launch-profile-test.XXXXXX)"
trap 'rm -f "$OUTPUT"' EXIT
c++ -std=c++17 -Wall -Wextra -Werror \
  "$SCRIPT_DIR/game_launch_profile_test.cpp" \
  "$PROJECT_DIR/services/GameLaunchProfile.cpp" \
  "$PROJECT_DIR/services/GameplayViewportResolver.cpp" \
  -o "$OUTPUT"
"$OUTPUT" "$PROJECT_DIR/retroarch-profiles/gb.cfg"
echo "Game launch profile tests passed"
