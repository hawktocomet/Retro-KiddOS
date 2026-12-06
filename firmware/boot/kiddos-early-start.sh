#!/bin/sh

LOG=/storage/.config/kiddos-boot.log
exec >>"$LOG" 2>&1

echo "===== KiddOS early launcher: $(date) ====="

KIDDOS=/storage/roms/.kiddos/kiddos-ui
READY=0
ATTEMPT=0
WIFI_CONFIG=/storage/.config/kiddos/wifi-enabled.conf

# The release systemd policy normally applies this before the early launcher.
# Keep the same preference behavior for existing stock-firmware startup hooks
# that only deploy this script. A missing file leaves development networking
# untouched, and a bad preference fails open without blocking child startup.
if [ -f "$WIFI_CONFIG" ]; then
    WIFI_PREFERENCE=$(cat "$WIFI_CONFIG" 2>/dev/null || true)
    case "$WIFI_PREFERENCE" in
        wifi-enabled=0|wifi-enabled=1)
            WIFI_ACTION=disable
            [ "$WIFI_PREFERENCE" = wifi-enabled=1 ] && WIFI_ACTION=enable
            WIFI_ATTEMPT=0
            while [ "$WIFI_ATTEMPT" -lt 15 ] &&
                  ! systemctl is-active --quiet connman.service; do
                WIFI_ATTEMPT=$((WIFI_ATTEMPT + 1))
                sleep 1
            done
            if systemctl is-active --quiet connman.service; then
                if /usr/bin/connmanctl "$WIFI_ACTION" wifi; then
                    echo "Applied saved Wi-Fi preference: $WIFI_ACTION"
                else
                    echo "Could not apply saved Wi-Fi preference; continuing startup."
                fi
            else
                echo "ConnMan did not become active; continuing startup without Wi-Fi policy."
            fi
            ;;
        *) echo "Invalid Wi-Fi preference; leaving ConnMan unchanged." ;;
    esac
fi

while [ "$ATTEMPT" -lt 45 ]; do
    if systemctl is-active --quiet kiddos-hardware.service &&
       [ -e /dev/input/js0 ] &&
       [ -e /dev/dri/card0 ] &&
       [ -x "$KIDDOS" ]; then
        READY=1
        break
    fi

    ATTEMPT=$((ATTEMPT + 1))
    sleep 1
done

if [ "$READY" != 1 ]; then
    echo "Early launcher timed out; existing startup hook will handle launch."
    exit 0
fi

if systemctl is-active --quiet kiddos-ui.service; then
    echo "KiddOS is already running; skipping early duplicate."
    exit 0
fi

echo "Hardware ready; launching KiddOS early."

if ! systemctl mask --runtime emustation.service; then
    echo "Could not mask EmulationStation; leaving fallback to startup hook."
    exit 0
fi

if ! systemd-run --no-block --service-type=exec --unit=kiddos-ui \
    --property=Restart=on-failure --property=RestartSec=2 \
    --setenv=HOME=/storage "$KIDDOS"; then
    echo "Early KiddOS launch failed; restoring EmulationStation."
    systemctl unmask --runtime emustation.service
else
    echo "Early KiddOS launch requested successfully."
fi
