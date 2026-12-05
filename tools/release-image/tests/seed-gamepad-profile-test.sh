#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../../.." && pwd)"
SCRIPT="$ROOT/tools/release-image/system/seed-gamepad-profile.sh"
TEMP="$(mktemp -d)"
trap 'rm -rf -- "$TEMP"' EXIT

SOURCE="$TEMP/release.cfg"
TARGET="$TEMP/storage/GO-Super Gamepad_SDL.cfg"
mkdir -p "$TEMP/storage"
cat > "$SOURCE" <<'EOF'
input_device = "GO-Super Gamepad"
input_a_btn = "1"
input_b_btn = "0"
input_r2_btn = "nul"
input_toggle_fast_forward_btn = "nul"
input_enable_hotkey_btn = "12"
EOF
cat > "$TARGET" <<'EOF'
input_device = "GO-Super Gamepad"
input_a_btn = "1"
input_b_btn = "0"
input_r2_btn = "7"
input_toggle_fast_forward_btn = "7"
input_enable_hotkey_btn = "12"
EOF

"$SCRIPT" "$SOURCE" "$TARGET"
grep -Fxq 'input_a_btn = "1"' "$TARGET"
grep -Fxq 'input_b_btn = "0"' "$TARGET"
grep -Fxq 'input_enable_hotkey_btn = "12"' "$TARGET"
grep -Fxq 'input_r2_btn = "nul"' "$TARGET"
grep -Fxq 'input_toggle_fast_forward_btn = "nul"' "$TARGET"
! grep -Eq '^input_(a|b|enable_hotkey)_btn = "nul"$' "$TARGET"

FIRST="$(sha256sum "$TARGET" | cut -d ' ' -f 1)"
"$SCRIPT" "$SOURCE" "$TARGET"
SECOND="$(sha256sum "$TARGET" | cut -d ' ' -f 1)"
[[ "$FIRST" == "$SECOND" ]]

MISSING="$TEMP/storage/missing.cfg"
"$SCRIPT" "$SOURCE" "$MISSING"
grep -Fxq 'input_r2_btn = "nul"' "$MISSING"
grep -Fxq 'input_toggle_fast_forward_btn = "nul"' "$MISSING"
"$SCRIPT" "$SOURCE" "$MISSING"

echo 'PASS: mute input isolation and storage migration are selective and idempotent'
