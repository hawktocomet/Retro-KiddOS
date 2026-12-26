#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
TEMP_DIR="$(mktemp -d /tmp/kiddos-gameplay-viewport.XXXXXX)"
trap 'rm -rf "$TEMP_DIR"' EXIT

"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror \
    "$SCRIPT_DIR/gameplay_viewport_resolver_test.cpp" \
    "$SCRIPT_DIR/../services/GameplayViewportResolver.cpp" \
    -o "$TEMP_DIR/gameplay-viewport-test"
"$TEMP_DIR/gameplay-viewport-test"
echo "Gameplay viewport resolver tests passed"
