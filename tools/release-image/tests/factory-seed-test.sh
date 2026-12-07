#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$1" && pwd)"
repo="$(cd "$(dirname "$0")/../../.." && pwd)"
mkdir "$2"
cd "$2"
mkdir bin

bash -n "$root/usr/bin/autostart.sh"
bash -n "$root/usr/bin/startservices.sh"

# Redirect the actual seeder into empty scratch storage. Simulate only the
# completed GAMES mount and skip the host-wide sync.
printf '#!/bin/sh\n[ "$1" = -q ] && [ "$2" = ./storage/roms ]\n' > bin/mountpoint
printf '#!/bin/sh\nexit 0\n' > bin/sync
chmod +x bin/mountpoint bin/sync
escaped_root="$(printf '%s' "$root" | sed 's/[&|\\]/\\&/g')"
sed -e 's|\([ =" ]\)/storage|\1./storage|g' \
    -e "s|/usr/share/kiddos-release|$escaped_root/usr/share/kiddos-release|g" \
    -e "s|^/usr/libexec/kiddos-seed-gamepad-profile|\"$escaped_root/usr/libexec/kiddos-seed-gamepad-profile\"|" \
    "$root/usr/libexec/kiddos-storage-seed" > seed.sh
PATH="$PWD/bin:$PATH" sh -e seed.sh

payload="$root/usr/share/kiddos-release/payload"
state=storage/.config/rpp-wireless-persist
test -f storage/.config/kiddos/release-seed-complete
test -x storage/.config/kiddos-early-start.sh
cmp "$repo/firmware/boot/kiddos-early-start.sh" storage/.config/kiddos-early-start.sh
diff -r "$payload/rpp-wireless-persist/overlays" "$state/overlays"
cmp "$payload/rpp-wireless-persist/aircrack.sha256" "$state/aircrack.sha256"
test "$(cat "$state/desired")" = aircrack

assets="$repo/device/working-ui/assets"
flat=storage/roms/.kiddos-ui-assets
for name in games movies music tv-shows; do
    cmp "$assets/cc0-icons/$name.png" "$flat/$name.png"
done
cmp "$assets/branding/retro-kiddos-emblem.png" "$flat/retro-kiddos-emblem.png"
for name in settings.png lock.png arrows-move.png circle-letter-a.png LICENSE; do
    cmp "$assets/tabler-icons/$name" "$flat/$name"
done
cmp "$assets/lucide-icons/LICENSE" "$flat/lucide-icons-LICENSE.txt"
test "$(find "$flat" -mindepth 1 | wc -l)" -eq 11

system_health="$root/usr/share/kiddos-release/wireless/health-check.sh"
test -x "$system_health"
grep -Fxq 'ExecStart=/bin/sh /usr/share/kiddos-release/wireless/health-check.sh' \
    "$root/usr/lib/systemd/system/rpp-wireless-health.service"
cmp "$system_health" "$state/health-check.sh"
for health in "$system_health" "$state/health-check.sh"; do
    # Exercise the predicate without running the service's rollback actions.
    sed -n '/^wifi_online() {$/,/^}$/p' "$health" |
        sed 's|/usr/bin/connmanctl|connmanctl|' > wifi-online.sh
    sh -ec '
        . ./wifi-online.sh
        connmanctl() { printf "%s\n" "$services"; }
        services="*AO Home wifi_a_managed_psk"
        wifi_online
        for services in "*AR Home wifi_a_managed_psk" "*AO Wired ethernet_a" "    Home wifi_a_managed_psk"; do
            if wifi_online; then exit 1; fi
        done
    '
done
echo 'PASS: factory startup syntax, first-boot seed, flat artwork and wireless health predicate'
