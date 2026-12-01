#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
TEMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TEMP_DIR"' EXIT

"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror \
    -I"$SCRIPT_DIR/.." \
    "$SCRIPT_DIR/multiplayer_inventory_test.cpp" \
    "$SCRIPT_DIR/../services/MultiplayerInventory.cpp" \
    "$SCRIPT_DIR/../services/MultiplayerCatalog.cpp" \
    -o "$TEMP_DIR/multiplayer-inventory-test"

"$TEMP_DIR/multiplayer-inventory-test"
