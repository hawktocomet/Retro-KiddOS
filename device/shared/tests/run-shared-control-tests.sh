#!/usr/bin/env bash
set -euo pipefail
SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
TEMP_DIR="$(mktemp -d)"
trap 'rm -f "$TEMP_DIR/audio-policy-test" "$TEMP_DIR/audio-output-policy-test" "$TEMP_DIR/mute-debounce-test" "$TEMP_DIR/audio-settings-test" "$TEMP_DIR/music-pocket-policy-test" "$TEMP_DIR/audio.conf" "$TEMP_DIR/audio.conf.lock"; rmdir "$TEMP_DIR" 2>/dev/null || true' EXIT
CXX="${CXX:-g++}"
"$CXX" -std=c++17 -Wall -Wextra -Werror \
    "$SCRIPT_DIR/audio_policy_test.cpp" -o "$TEMP_DIR/audio-policy-test"
"$CXX" -std=c++17 -Wall -Wextra -Werror \
    "$SCRIPT_DIR/audio_output_policy_test.cpp" \
    -o "$TEMP_DIR/audio-output-policy-test"
"$CXX" -std=c++17 -Wall -Wextra -Werror \
    "$SCRIPT_DIR/mute_debounce_policy_test.cpp" -o "$TEMP_DIR/mute-debounce-test"
"$CXX" -std=c++17 -Wall -Wextra -Werror \
    "$SCRIPT_DIR/audio_settings_store_test.cpp" -o "$TEMP_DIR/audio-settings-test"
"$CXX" -std=c++17 -Wall -Wextra -Werror \
    "$SCRIPT_DIR/music_pocket_policy_test.cpp" -o "$TEMP_DIR/music-pocket-policy-test"
"$TEMP_DIR/audio-policy-test"
"$TEMP_DIR/audio-output-policy-test"
"$TEMP_DIR/mute-debounce-test"
"$TEMP_DIR/audio-settings-test" "$TEMP_DIR"
"$TEMP_DIR/music-pocket-policy-test"
bash "$SCRIPT_DIR/../../../tools/release-image/tests/retroarch-input-regression-test.sh"
