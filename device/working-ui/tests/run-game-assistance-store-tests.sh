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
python3 "$PROJECT_DIR/../../tools/game-assistance/test-cheat-catalog-generator.py"
bundle_relative="$(sed -n 's/.*kCatalogDirectory\[\] = "\([^"]*\)";.*/\1/p' \
    "$PROJECT_DIR/services/GameAssistanceCatalogTrust.hpp")"
[[ -n "$bundle_relative" ]] || { echo "Game Assistance catalog trust header is invalid" >&2; exit 1; }
python3 "$PROJECT_DIR/../../tools/game-assistance/validate-cheat-catalog.py" \
    "$PROJECT_DIR/cheat-data/$bundle_relative" \
    --trust-header "$PROJECT_DIR/services/GameAssistanceCatalogTrust.hpp"
echo "Game assistance store tests passed"
