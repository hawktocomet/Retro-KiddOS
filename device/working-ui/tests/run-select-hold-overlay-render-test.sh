#!/usr/bin/env bash
set -euo pipefail

test_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
source_dir="$(cd -- "$test_dir/.." && pwd)"
[[ $# == 2 || $# == 3 ]] || {
    echo "usage: $0 Cabin-Bold.ttf output-dir [720x720-bezel.png]" >&2
    exit 2
}
binary="$(mktemp /tmp/kiddos-select-hold-preview.XXXXXX)"
trap 'rm -f "$binary"' EXIT
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror \
    $(pkg-config --cflags sdl2 SDL2_image SDL2_ttf) \
    "$test_dir/select_hold_overlay_preview.cpp" \
    "$source_dir/ui/ArtworkGrid.cpp" \
    $(pkg-config --libs sdl2 SDL2_image SDL2_ttf) -o "$binary"
"$binary" "$@"
