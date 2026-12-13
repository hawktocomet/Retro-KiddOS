#!/usr/bin/env bash
set -euo pipefail
SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
OUTPUT="${KIDDOS_SHARED_HEADER_TEST_OUTPUT:-${TMPDIR:-/tmp}/kiddos-shared-header-test}"
g++ -std=c++17 -Wall -Wextra -Werror \
    $(pkg-config --cflags sdl2) \
    "$SCRIPT_DIR/shared_header_logic_test.cpp" -o "$OUTPUT"
"$OUTPUT"
printf 'Shared header mapping and theme badge tests passed.\n'
