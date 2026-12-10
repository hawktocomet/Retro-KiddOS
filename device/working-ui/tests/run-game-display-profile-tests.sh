#!/usr/bin/env bash
set -euo pipefail
SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(cd -- "$SCRIPT_DIR/.." && pwd)"
OUTPUT="$(mktemp /tmp/kiddos-game-display-profile-test.XXXXXX)"
trap 'rm -f "$OUTPUT"' EXIT
c++ -std=c++17 -Wall -Wextra -Werror \
  "$SCRIPT_DIR/game_display_profile_store_test.cpp" \
  "$PROJECT_DIR/services/GameDisplayProfileStore.cpp" \
  -o "$OUTPUT"
"$OUTPUT"
echo "Game display profile tests passed"
