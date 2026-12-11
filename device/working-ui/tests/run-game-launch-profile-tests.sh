#!/usr/bin/env bash
set -euo pipefail
SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(cd -- "$SCRIPT_DIR/.." && pwd)"
OUTPUT="$(mktemp /tmp/kiddos-game-launch-profile-test.XXXXXX)"
TEMP_DIR="$(mktemp -d /tmp/kiddos-game-launch-profile.XXXXXX)"
trap 'rm -f "$OUTPUT"; rm -rf "$TEMP_DIR"' EXIT
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
python3 "$ROOT/tools/release-image/generate-gameplay-bezel-catalog.py" \
  --manifest "$ROOT/design/kiddos-bezels/viewports.json" \
  --output "$TEMP_DIR/GameplayBezelCatalog.hpp" --all >/dev/null
c++ -std=c++17 -Wall -Wextra -Werror \
  -I"$TEMP_DIR" \
  "$SCRIPT_DIR/game_launch_profile_test.cpp" \
  "$PROJECT_DIR/services/GameLaunchProfile.cpp" \
  "$PROJECT_DIR/services/GameplayViewportResolver.cpp" \
  -o "$OUTPUT"
"$OUTPUT" "$PROJECT_DIR/retroarch-profiles/gb.cfg"
echo "Game launch profile tests passed"
