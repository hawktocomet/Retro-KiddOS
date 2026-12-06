#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT="${TMPDIR:-/tmp}/kiddos-music-metadata-reader-test"
${CXX:-c++} -std=c++17 -Wall -Wextra -Werror \
  "$ROOT/tests/music_metadata_reader_test.cpp" \
  "$ROOT/services/MusicMetadataReader.cpp" -o "$OUT"
"$OUT"
rm -f "$OUT"
