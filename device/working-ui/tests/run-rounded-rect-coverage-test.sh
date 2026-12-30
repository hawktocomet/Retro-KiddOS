#!/usr/bin/env bash
set -euo pipefail
SCRIPT_DIR="$(cd -- "$(dirname -- "$0")" && pwd)"
binary="$(mktemp)"
trap 'rm -f "$binary"' EXIT
g++ -std=c++17 -O2 -Wall -Wextra -Werror \
    "$SCRIPT_DIR/rounded_rect_coverage_test.cpp" -o "$binary"
"$binary"
