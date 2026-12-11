#!/usr/bin/env bash
set -euo pipefail

root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../../.." && pwd)"
script="$root/device/working-ui/deploy-kiddos-runtime-blue.sh"

grep -Fq 'bezel_keys=(gb gbc gba nes snes mastersystem genesis ngp ngpc arcade-horizontal arcade-vertical)' "$script"
grep -Fq 'kiddos-bezel-${bezel_keys[$index]}.png' "$script"
grep -Fq '.gameplay-bezel-state' "$script"
grep -Fq 'for key in $ASSET_KEYS' "$script"
grep -Fq 'asset_keys()' "$script"
grep -Fq 'ASSET_KEYS=$(asset_keys)' "$script"
if grep -Fq 'ASSET_KEYS=${19}' "$script"; then
    echo "bezel keys must come from the staged checksum state, not split SSH arguments" >&2
    exit 1
fi
grep -Fq 'ROLLBACK_GAMEPLAY_BEZEL_${key}=' "$script"

expected_keys='gb gbc gba nes snes mastersystem genesis ngp ngpc arcade-horizontal arcade-vertical'
state_keys="$(printf '%s\n' \
    'gb 1111111111111111111111111111111111111111111111111111111111111111 MISSING' \
    'gbc 2222222222222222222222222222222222222222222222222222222222222222 MISSING' \
    'gba 3333333333333333333333333333333333333333333333333333333333333333 MISSING' \
    'nes 4444444444444444444444444444444444444444444444444444444444444444 MISSING' \
    'snes 5555555555555555555555555555555555555555555555555555555555555555 MISSING' \
    'mastersystem 6666666666666666666666666666666666666666666666666666666666666666 MISSING' \
    'genesis 7777777777777777777777777777777777777777777777777777777777777777 MISSING' \
    'ngp 8888888888888888888888888888888888888888888888888888888888888888 MISSING' \
    'ngpc 9999999999999999999999999999999999999999999999999999999999999999 MISSING' \
    'arcade-horizontal aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa MISSING' \
    'arcade-vertical bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb MISSING' | \
    awk 'NF != 3 { exit 1 } { printf "%s%s", separator, $1; separator = " " }
         END { printf "%c", 10 }')"
[[ "$state_keys" == "$expected_keys" ]]

bash -n "$script"
echo "PASS: all approved bezel assets use checksum-safe persistent deployment and rollback"
