#!/bin/sh
# Reuses the generated machine-id and persists a unique device hostname.
set -eu

STATE=/storage/.config/kiddos/hostname
if [ ! -s /etc/machine-id ]; then
    /usr/bin/systemd-machine-id-setup
fi

if [ ! -s "$STATE" ]; then
    machine_id=$(tr -d '\n' < /etc/machine-id)
    [ "${#machine_id}" -ge 8 ] || exit 1
    temp="$STATE.tmp.$$"
    printf 'kiddos-%s\n' "$(printf '%s' "$machine_id" | cut -c1-8)" > "$temp"
    chmod 0600 "$temp"
    mv "$temp" "$STATE"
fi

hostname=$(cat "$STATE")
case "$hostname" in
    kiddos-[a-f0-9][a-f0-9][a-f0-9][a-f0-9][a-f0-9][a-f0-9][a-f0-9][a-f0-9]) ;;
    *) echo 'invalid persisted KiddOS hostname' >&2; exit 1 ;;
esac
/bin/hostname "$hostname"
