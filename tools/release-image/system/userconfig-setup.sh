#!/bin/sh
# Stock V1.1.3 user configuration copy with checked, retryable completion.
set -eu

CONFIG_SOURCE=${KIDDOS_USERCONFIG_SOURCE:-/usr/config}
CONFIG_ROOT=${KIDDOS_USERCONFIG_ROOT:-/storage/.config}
STORAGE_ROOT=${KIDDOS_USERCONFIG_STORAGE:-/storage}
CONFIGURED=${KIDDOS_USERCONFIG_MARKER:-$STORAGE_ROOT/.configured}
RSYNC=${KIDDOS_RSYNC:-rsync}
SYNC=${KIDDOS_SYNC:-sync}
DIAGNOSTICS=${KIDDOS_BOOT_DIAGNOSTICS:-/usr/libexec/kiddos-boot-diagnostics}

diagnostic() {
	"$DIAGNOSTICS" event "stock-userconfig $*" >/dev/null 2>&1 || true
}

diagnostic phase=started

if [ -e "$CONFIGURED" ] &&
   [ "$(cat "$CONFIGURED" 2>/dev/null || true)" != 'stock-userconfig-v1' ]; then
    rm -f -- "$CONFIGURED"
fi

if [ ! -e "$CONFIGURED" ]; then
    mkdir -p "$CONFIG_ROOT"

    # Remove stale sample files only when their stock counterpart exists.
    find "$CONFIG_ROOT" -name '*.sample' -type f -print 2>/dev/null |
        while IFS= read -r sample; do
            relative=${sample#"$CONFIG_ROOT"/}
            if [ -f "$CONFIG_SOURCE/$relative" ]; then
                rm -f -- "$sample"
            fi
        done

    # --delay-updates stages each file before rename, so interruption cannot
    # publish a truncated target. A nonzero rsync status must leave no marker;
    # --ignore-existing keeps real user choices intact on a retry.
    "$RSYNC" -a --ignore-existing --delay-updates \
        --exclude=es-theme-art-book-next --exclude=es_systems.cfg \
        "$CONFIG_SOURCE"/* "$CONFIG_ROOT"/

    os_arch=$(cat "$CONFIG_SOURCE/.OS_ARCH")
    case "$os_arch" in
        RG351P)
            cp -f "$CONFIG_SOURCE/splash/splash-480l.png" \
                "$CONFIG_ROOT/emulationstation/resources/logo.png"
            ;;
        RG351V|RG351MP|RPPOCKET)
            cp -f "$CONFIG_SOURCE/splash/splash-640.png" \
                "$CONFIG_ROOT/emulationstation/resources/logo.png"
            ;;
        RG552)
            cp -f "$CONFIG_SOURCE/splash/splash-1920l.png" \
                "$CONFIG_ROOT/emulationstation/resources/logo.png"
            ;;
    esac

    marker_tmp="$CONFIGURED.tmp.$$"
    trap 'rm -f -- "$marker_tmp"' EXIT HUP INT TERM
    printf 'stock-userconfig-v1\n' > "$marker_tmp"
    chmod 0600 "$marker_tmp"
    "$SYNC"
    mv -f -- "$marker_tmp" "$CONFIGURED"
    "$SYNC"
    trap - EXIT HUP INT TERM
    diagnostic phase=completed result=initialized
else
    diagnostic phase=completed result=already-initialized
fi
