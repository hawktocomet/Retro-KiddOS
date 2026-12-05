#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../../.." && pwd)"
PROFILE="$ROOT/device/working-ui/retroarch-profiles/GO-Super Gamepad.cfg"
REMAP="$ROOT/device/working-ui/retroarch-profiles/Gambatte.rmp"
SEEDER="$ROOT/tools/release-image/system/kiddos-storage-seed.sh"
BUILDER="$ROOT/tools/release-image/build.sh"

for key in input_r2_btn input_toggle_fast_forward_btn; do
    grep -Fxq "$key = \"nul\"" "$PROFILE"
done
grep -Fxq 'input_player1_btn_x = "14"' "$REMAP"
grep -Fxq 'input_player1_btn_y = "15"' "$REMAP"
grep -Fq 'Gambatte/Gambatte.rmp' "$BUILDER"
grep -Fq 'GO-Super Gamepad.cfg" joypad' "$BUILDER"
grep -Fq 'GO-Super Gamepad_SDL.cfg" joypad' "$BUILDER"
grep -Fq 'seed-gamepad-profile' "$SEEDER"
grep -Fq 'GO-Super Gamepad.cfg' "$SEEDER"
grep -Fq 'GO-Super Gamepad_SDL.cfg' "$SEEDER"
for profile in gb.cfg gbc.cfg; do
    grep -Fxq 'input_remapping_directory = "/storage/.config/kiddos/retroarch/remaps"' \
        "$ROOT/device/working-ui/retroarch-profiles/$profile"
done

echo 'PASS: udev and SDL mute bindings, Gambatte X/Y neutral remap and persistent image seeding are configured'
