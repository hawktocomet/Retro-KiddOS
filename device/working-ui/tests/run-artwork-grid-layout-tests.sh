#!/usr/bin/env bash
set -euo pipefail
SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
OUTPUT="$(mktemp /tmp/kiddos-artwork-grid-layout.XXXXXX)"
trap 'rm -f "$OUTPUT"' EXIT
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror \
    "$SCRIPT_DIR/artwork_grid_layout_test.cpp" -o "$OUTPUT"
"$OUTPUT"
echo "Artwork grid layout tests passed"
