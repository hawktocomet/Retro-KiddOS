#!/usr/bin/env bash
set -euo pipefail
SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(cd -- "$SCRIPT_DIR/.." && pwd)"
OUTPUT="$(mktemp /tmp/kiddos-game-assistance-test.XXXXXX)"
trap 'python3 -c "import os,sys; os.unlink(sys.argv[1]) if os.path.exists(sys.argv[1]) else None" "$OUTPUT"' EXIT
c++ -std=c++17 -Wall -Wextra -Werror \
    "$SCRIPT_DIR/game_assistance_store_test.cpp" \
    "$PROJECT_DIR/services/GameAssistanceStore.cpp" \
    -o "$OUTPUT"
if [[ -n "${KIDDOS_BUBBLE_BOBBLE_ROM:-}" ]]; then
    "$OUTPUT" "$PROJECT_DIR/cheat-data" "$KIDDOS_BUBBLE_BOBBLE_ROM"
else
    "$OUTPUT" "$PROJECT_DIR/cheat-data"
fi
echo "Game assistance store tests passed"
