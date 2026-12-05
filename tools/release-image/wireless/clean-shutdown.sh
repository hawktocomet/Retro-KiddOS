#!/bin/sh
# Called only during orderly shutdown; mark only a previously healthy attempt.

set -u
STATE=/storage/.config/rpp-wireless-persist
BOOT_ID=$(cat /proc/sys/kernel/random/boot_id 2>/dev/null || echo unknown)
LOG="$STATE/logs/state-machine.log"
attempt=$(cat "$STATE/attempt" 2>/dev/null || true)
healthy=$(cat "$STATE/healthy" 2>/dev/null || true)
desired=$(cat "$STATE/desired" 2>/dev/null || true)

[ -d "$STATE" ] || exit 0

if [ -n "$desired" ] && [ "$attempt" = "$BOOT_ID" ] && [ "$healthy" = "$BOOT_ID" ]; then
    printf '%s\n' "$attempt" > "$STATE/clean.tmp.$$" && mv -f "$STATE/clean.tmp.$$" "$STATE/clean"
    sync
    printf '%s boot=%s shutdown=clean-marker-written mode=%s\n' \
        "$(date -u '+%Y-%m-%dT%H:%M:%SZ')" "$BOOT_ID" "$desired" >> "$LOG"
else
    printf '%s boot=%s shutdown=not-certified desired=%s attempt=%s healthy=%s\n' \
        "$(date -u '+%Y-%m-%dT%H:%M:%SZ')" "$BOOT_ID" "$desired" "$attempt" "$healthy" >> "$LOG"
fi
