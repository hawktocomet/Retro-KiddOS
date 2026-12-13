#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
TEMP_DIR="$(mktemp -d /tmp/kiddos-gameplay-viewport.XXXXXX)"
trap 'rm -rf "$TEMP_DIR"' EXIT

python3 "$ROOT/tools/release-image/generate-gameplay-bezel-catalog.py" \
    --manifest "$ROOT/design/kiddos-bezels/viewports.json" \
    --output "$TEMP_DIR/GameplayBezelCatalog.hpp" --all >/dev/null
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror \
    -I"$TEMP_DIR" \
    "$SCRIPT_DIR/gameplay_viewport_resolver_test.cpp" \
    "$SCRIPT_DIR/../services/GameplayViewportResolver.cpp" \
    -o "$TEMP_DIR/gameplay-viewport-test"
"$TEMP_DIR/gameplay-viewport-test"
echo "Gameplay viewport resolver tests passed"
