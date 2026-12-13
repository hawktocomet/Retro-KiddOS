#!/usr/bin/env bash
set -euo pipefail

root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../../.." && pwd)"
script="$root/device/working-ui/deploy-kiddos-ui-blue.sh"
grep -Fq 'target=/storage/roms/.kiddos/kiddos-ui' "$script"
grep -Fq 'backup="$target.pre-stabilization-$deploy_id"' "$script"
grep -Fq 'UI_SHA256=' "$script"
grep -Fq 'INSTALLED_SHA256=' "$script"
grep -Fq 'umask 077; cat >' "$script"
grep -Fq 'kiddos-hardware.service connman.service sshd.service' "$script"
grep -Fq 'mountpoint -q /storage/roms' "$script"
if grep -Eq '/storage/\.config/retroarch|/storage/\.config/kiddos/(slots|experience|mpv-input)' "$script"; then
    echo "FAIL: Blue UI deployment must not touch device configuration" >&2
    exit 1
fi

set +e
env -u KIDDOS_DEVICE bash "$script" >/tmp/kiddos-blue-deploy-no-target.out 2>&1
status=$?
set -e
[[ "$status" -eq 2 ]]
grep -Fq 'Set KIDDOS_DEVICE=kiddos-blue' /tmp/kiddos-blue-deploy-no-target.out
rm -f /tmp/kiddos-blue-deploy-no-target.out
bash -n "$script"
echo "PASS: Blue deploy scope is executable-only with preflight and rollback"
