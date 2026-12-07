#!/bin/sh
# Installs only missing KiddOS files after stock first-boot resize completed.
set -eu

PAYLOAD=/usr/share/kiddos-release/payload
WIRELESS=/usr/share/kiddos-release/wireless
DONE=/storage/.config/kiddos/release-seed-complete
LOG=/storage/.config/kiddos/release-seed.log

log() { printf '%s %s\n' "$(date -u '+%Y-%m-%dT%H:%M:%SZ')" "$*" >> "$LOG"; }
exists() { [ -e "$1" ] || [ -L "$1" ]; }

if exists "$DONE"; then
    exit 0
fi

# Stock V1.1.3 removes the resize marker before resizing, then reboots. Requiring
# the new GAMES mount avoids writing into /storage while that operation is live.
attempt=0
while :; do
    if [ ! -e /storage/.please_resize_me ] && mountpoint -q /storage/roms; then
        break
    fi
    attempt=$((attempt + 1))
    if [ "$attempt" -ge 1800 ]; then
        echo 'timed out waiting for stock storage resize and GAMES mount' >&2
        exit 1
    fi
    sleep 1
done

mkdir -p /storage/.config/kiddos /storage/.config/system.d \
    /storage/.config/kiddos/retroarch /storage/.config/retroarch \
    /storage/roms/.kiddos /storage/roms/.kiddos-ui-assets \
    /storage/.config/rpp-wireless-persist /storage/joypads
log 'storage resize complete; seeding missing files'

install_missing() {
    source=$1 target=$2 mode=$3
    if exists "$target"; then return 0; fi
    mkdir -p "$(dirname "$target")"
    temp="$target.kiddos-new.$$"
    install -m "$mode" "$source" "$temp"
    if exists "$target"; then
        rm -f "$temp"
    else
        mv "$temp" "$target"
    fi
}

copy_tree_missing() {
    source_root=$1 target_root=$2
    [ -d "$source_root" ] || return 1
    find "$source_root" -type f -print | while IFS= read -r source; do
        relative=${source#"$source_root"/}
        mode=0644
        case "$source" in
            *.sh) mode=0755 ;;
            *) if [ -x "$source" ]; then mode=0755; fi ;;
        esac
        install_missing "$source" "$target_root/$relative" "$mode"
    done
}

copy_tree_missing "$PAYLOAD/storage/roms/.kiddos" /storage/roms/.kiddos
copy_tree_missing "$PAYLOAD/storage/roms/.kiddos-ui-assets" \
    /storage/roms/.kiddos-ui-assets
copy_tree_missing "$PAYLOAD/storage/cores" /storage/cores
copy_tree_missing "$PAYLOAD/storage/joypads" /storage/joypads
copy_tree_missing "$PAYLOAD/storage/.config/kiddos" \
    /storage/.config/kiddos
copy_tree_missing "$PAYLOAD/storage/.config/retroarch" \
    /storage/.config/retroarch

# Upgrade the udev and SDL profiles used by the device. The volume rocker
# inward press belongs exclusively to KiddOS mute; preserve all other
# per-device mappings while disabling its RetroArch R2/fast-forward bindings.
/usr/libexec/kiddos-seed-gamepad-profile \
    "$PAYLOAD/storage/joypads/GO-Super Gamepad.cfg" \
    "/storage/joypads/GO-Super Gamepad.cfg"
/usr/libexec/kiddos-seed-gamepad-profile \
    "$PAYLOAD/storage/joypads/GO-Super Gamepad_SDL.cfg" \
    "/storage/joypads/GO-Super Gamepad_SDL.cfg"

copy_tree_missing "$WIRELESS" /storage/.config/rpp-wireless-persist
copy_tree_missing "$PAYLOAD/rpp-wireless-persist" \
    /storage/.config/rpp-wireless-persist

install_missing "$PAYLOAD/storage/.config/kiddos-early-start.sh" \
    /storage/.config/kiddos-early-start.sh 0755
install_missing "$PAYLOAD/audio.conf" /storage/.config/kiddos/audio.conf 0600
install_missing "$PAYLOAD/rpp-wireless-persist/aircrack.sha256" \
    /storage/.config/rpp-wireless-persist/aircrack.sha256 0600
install_missing "$PAYLOAD/rpp-wireless-persist/desired" \
    /storage/.config/rpp-wireless-persist/desired 0600
sync
temp="$DONE.tmp.$$"
printf 'seed-version=1\nsource=stock-v1.1.3\n' > "$temp"
chmod 0600 "$temp"
mv "$temp" "$DONE"
log 'storage seeding completed; Aircrack selection is armed for a later boot'
sync
