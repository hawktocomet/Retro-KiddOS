#!/usr/bin/env bash
set -euo pipefail
SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
OUTPUT="$(mktemp /tmp/kiddos-media-display-profile-test.XXXXXX)"
trap 'rm -f "$OUTPUT"' EXIT
c++ -std=c++17 -Wall -Wextra -Werror \
    "$SCRIPT_DIR/media_display_profile_store_test.cpp" \
    "$SCRIPT_DIR/../services/MediaDisplayProfileStore.cpp" \
    -o "$OUTPUT"
"$OUTPUT"
echo "Media display profile tests passed"
