#!/usr/bin/env bash
set -euo pipefail

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
repo_root="$(cd "$script_dir/../../.." && pwd)"
tmp_dir="$(mktemp -d)"
trap 'rm -rf "$tmp_dir"' EXIT

"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror \
    "$script_dir/wifi_media_launch_test.cpp" -o "$tmp_dir/wifi-media-launch-test"
"$tmp_dir/wifi-media-launch-test"
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror \
    "$script_dir/gameplay_overlay_load_tracker_test.cpp" \
    -o "$tmp_dir/gameplay-overlay-load-tracker-test"
"$tmp_dir/gameplay-overlay-load-tracker-test"
python3 "$repo_root/tools/release-image/tests/wifi-media-launch-contract-test.py"
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -pthread \
    "$script_dir/game_audio_preparation_test.cpp" \
    -o "$tmp_dir/game-audio-preparation-test"
"$tmp_dir/game-audio-preparation-test"
python3 "$repo_root/tools/release-image/tests/game-audio-preparation-contract-test.py"
