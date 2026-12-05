#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
OUT="${TMPDIR:-/tmp}/kiddos-game-progress-store-test"
${CXX:-c++} -std=c++17 -Wall -Wextra -Werror \
  "$ROOT/working-ui/tests/game_progress_store_test.cpp" \
  "$ROOT/working-ui/services/GameProgressStore.cpp" \
  -o "$OUT"
"$OUT"
rm -f "$OUT"
