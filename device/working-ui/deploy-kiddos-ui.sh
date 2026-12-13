#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 hawktocomet

deploy_kiddos() {
    local mode="${1:-incremental}"
    local script_dir
    script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)" || return 1
    bash "$script_dir/deploy-kiddos-ui-incremental.sh" "$mode"
}

rollback_kiddos() {
    local BACKUP="${1:-}"
    local CONFIG_BACKUP="${2:-}"
    local GB_PROFILE_BACKUP="${3:-__UNCHANGED__}"
    local GBC_PROFILE_BACKUP="${4:-__UNCHANGED__}"
    local JOY_PROFILE_BACKUP="${5:-__UNCHANGED__}"
    local HELPER_BACKUP="${6:-__UNCHANGED__}"
    local EARLY_SCRIPT_BACKUP="${7:-__UNCHANGED__}"
    local EARLY_UNIT_BACKUP="${8:-__UNCHANGED__}"
    local ASSETS_BACKUP="${9:-__UNCHANGED__}"
    local REMAP_BACKUP="${10:-__UNCHANGED__}"
    local JOY_RUNTIME_BACKUP="${11:-__UNCHANGED__}"
    local REMOTE TARGET HELPER_TARGET CONFIG_TARGET PROFILE_DIR ASSETS_TARGET
    local REMAP_TARGET JOY_RUNTIME_TARGET RESTORE_PROFILES=0

    REMOTE="${KIDDOS_DEVICE:-}"
    if [[ -z "$REMOTE" ]]; then
        echo "ERROR: Set KIDDOS_DEVICE to the authorized root@device target before rollback." >&2
        return 2
    fi
    TARGET="/storage/roms/.kiddos/kiddos-ui"
    HELPER_TARGET="/storage/roms/.kiddos/wifi_helper.py"
    CONFIG_TARGET="/storage/.config/kiddos/mpv-input.conf"
    PROFILE_DIR="/storage/.config/kiddos/retroarch"
    ASSETS_TARGET="/storage/roms/.kiddos-ui-assets"
    REMAP_TARGET="/storage/.config/kiddos/retroarch/remaps/Gambatte/Gambatte.rmp"
    JOY_RUNTIME_TARGET="/tmp/joypads/GO-Super Gamepad.cfg"

    if [[ -z "$BACKUP" || -z "$CONFIG_BACKUP" ]]; then
        echo "Usage: $0 rollback EXECUTABLE_BACKUP MPV_CONFIG_BACKUP|- [GB_PROFILE_BACKUP|__UNCHANGED__|- GBC_PROFILE_BACKUP|__UNCHANGED__|- CONTROLLER_PROFILE_BACKUP|__UNCHANGED__|- [WIFI_HELPER_BACKUP|- [EARLY_SCRIPT_BACKUP|- [EARLY_UNIT_BACKUP|- [UI_ASSETS_BACKUP|__UNCHANGED__|- [GAMBATTE_REMAP_BACKUP|__UNCHANGED__|- [RUNTIME_CONTROLLER_PROFILE_BACKUP|__UNCHANGED__|-]]]]]]]"
        return 2
    fi

    if [[ "$GB_PROFILE_BACKUP" != "__UNCHANGED__" || "$GBC_PROFILE_BACKUP" != "__UNCHANGED__" || "$JOY_PROFILE_BACKUP" != "__UNCHANGED__" ]]; then
        if [[ "$GB_PROFILE_BACKUP" == "__UNCHANGED__" || "$GBC_PROFILE_BACKUP" == "__UNCHANGED__" || "$JOY_PROFILE_BACKUP" == "__UNCHANGED__" ]]; then
            echo "ERROR: Supply all three profile arguments, or use __UNCHANGED__ for all three."
            return 2
        fi
        RESTORE_PROFILES=1
    fi

    if [[ "$HELPER_BACKUP" == "-" ]]; then
        echo "Wi-Fi helper: restore previous absent state"
    elif [[ "$HELPER_BACKUP" != "__UNCHANGED__" ]]; then
        echo "Wi-Fi helper backup: $HELPER_BACKUP"
    else
        echo "Wi-Fi helper: unchanged (legacy rollback command)"
    fi

    if [[ "$EARLY_SCRIPT_BACKUP" == "-" ]]; then
        echo "Early-start script: restore previous absent state"
    elif [[ "$EARLY_SCRIPT_BACKUP" != "__UNCHANGED__" ]]; then
        echo "Early-start script backup: $EARLY_SCRIPT_BACKUP"
    fi
    if [[ "$EARLY_UNIT_BACKUP" == "-" ]]; then
        echo "Early-start unit: restore previous absent state"
    elif [[ "$EARLY_UNIT_BACKUP" != "__UNCHANGED__" ]]; then
        echo "Early-start unit backup: $EARLY_UNIT_BACKUP"
    fi
    if [[ "$ASSETS_BACKUP" == "-" ]]; then
        echo "UI assets: restore previous absent state"
    elif [[ "$ASSETS_BACKUP" != "__UNCHANGED__" ]]; then
        echo "UI asset backup: $ASSETS_BACKUP"
    fi

    echo "===== RESTORING EXECUTABLE AND CONFIGURATION ====="
    if [[ "$RESTORE_PROFILES" -eq 1 ]]; then
        echo "GB profile backup: $GB_PROFILE_BACKUP"
        echo "GBC profile backup: $GBC_PROFILE_BACKUP"
        echo "Controller profile backup: $JOY_PROFILE_BACKUP"
    else
        echo "Legacy rollback mode: leaving RetroArch profiles unchanged."
    fi

    ssh "$REMOTE" sh -s -- \
        "$TARGET" "$BACKUP" "$CONFIG_TARGET" "$CONFIG_BACKUP" \
        "$PROFILE_DIR" "$GB_PROFILE_BACKUP" "$GBC_PROFILE_BACKUP" "$JOY_PROFILE_BACKUP" "$RESTORE_PROFILES" "$HELPER_BACKUP" "$EARLY_SCRIPT_BACKUP" "$EARLY_UNIT_BACKUP" "$ASSETS_TARGET" "$ASSETS_BACKUP" "$REMAP_TARGET" "$REMAP_BACKUP" "$JOY_RUNTIME_TARGET" "$JOY_RUNTIME_BACKUP" <<'REMOTE_SCRIPT'
TARGET="$1"
BACKUP="$2"
CONFIG_TARGET="$3"
CONFIG_BACKUP="$4"
PROFILE_DIR="$5"
GB_PROFILE_BACKUP="$6"
GBC_PROFILE_BACKUP="$7"
JOY_PROFILE_BACKUP="$8"
RESTORE_PROFILES="$9"
HELPER_BACKUP="${10}"
EARLY_SCRIPT_BACKUP="${11}"
EARLY_UNIT_BACKUP="${12}"
ASSETS_TARGET="${13}"
ASSETS_BACKUP="${14}"
REMAP_TARGET="${15}"
REMAP_BACKUP="${16}"
JOY_RUNTIME_TARGET="${17}"
JOY_RUNTIME_BACKUP="${18}"
HELPER_TARGET="/storage/roms/.kiddos/wifi_helper.py"
EARLY_SCRIPT_TARGET="/storage/.config/kiddos-early-start.sh"
EARLY_UNIT_TARGET="/storage/.config/system.d/kiddos-early.service"

GB_TARGET="$PROFILE_DIR/gb.cfg"
GBC_TARGET="$PROFILE_DIR/gbc.cfg"
JOY_TARGET="/storage/joypads/GO-Super Gamepad.cfg"

if [ ! -f "$BACKUP" ]; then
    echo "ERROR: Executable backup not found: $BACKUP"
    exit 1
fi
if [ "$CONFIG_BACKUP" != "-" ] && [ ! -f "$CONFIG_BACKUP" ]; then
    echo "ERROR: MPV config backup not found: $CONFIG_BACKUP"
    exit 1
fi
if [ "$HELPER_BACKUP" != "__UNCHANGED__" ] &&
   [ "$HELPER_BACKUP" != "-" ] && [ ! -f "$HELPER_BACKUP" ]; then
    echo "ERROR: Wi-Fi helper backup not found: $HELPER_BACKUP"
    exit 1
fi
if [ "$EARLY_SCRIPT_BACKUP" != "__UNCHANGED__" ] &&
   [ "$EARLY_SCRIPT_BACKUP" != "-" ] && [ ! -f "$EARLY_SCRIPT_BACKUP" ]; then
    echo "ERROR: Early-start script backup not found: $EARLY_SCRIPT_BACKUP"
    exit 1
fi
if [ "$EARLY_UNIT_BACKUP" != "__UNCHANGED__" ] &&
   [ "$EARLY_UNIT_BACKUP" != "-" ] && [ ! -f "$EARLY_UNIT_BACKUP" ]; then
    echo "ERROR: Early-start unit backup not found: $EARLY_UNIT_BACKUP"
    exit 1
fi
if [ "$ASSETS_BACKUP" != "__UNCHANGED__" ] &&
   [ "$ASSETS_BACKUP" != "-" ] && [ ! -d "$ASSETS_BACKUP" ]; then
    echo "ERROR: UI asset backup directory not found: $ASSETS_BACKUP"
    exit 1
fi
if [ "$REMAP_BACKUP" != "__UNCHANGED__" ] &&
   [ "$REMAP_BACKUP" != "-" ] && [ ! -f "$REMAP_BACKUP" ]; then
    echo "ERROR: Gambatte remap backup not found: $REMAP_BACKUP"
    exit 1
fi
if [ "$JOY_RUNTIME_BACKUP" != "__UNCHANGED__" ] &&
   [ "$JOY_RUNTIME_BACKUP" != "-" ] && [ ! -f "$JOY_RUNTIME_BACKUP" ]; then
    echo "ERROR: Runtime controller profile backup not found: $JOY_RUNTIME_BACKUP"
    exit 1
fi
if [ "$RESTORE_PROFILES" -eq 1 ]; then
    if [ "$GB_PROFILE_BACKUP" != "-" ] && [ ! -f "$GB_PROFILE_BACKUP" ]; then
        echo "ERROR: GB profile backup not found: $GB_PROFILE_BACKUP"
        exit 1
    fi
    if [ "$GBC_PROFILE_BACKUP" != "-" ] && [ ! -f "$GBC_PROFILE_BACKUP" ]; then
        echo "ERROR: GBC profile backup not found: $GBC_PROFILE_BACKUP"
        exit 1
    fi
    if [ "$JOY_PROFILE_BACKUP" != "-" ] && [ ! -f "$JOY_PROFILE_BACKUP" ]; then
        echo "ERROR: Controller profile backup not found: $JOY_PROFILE_BACKUP"
        exit 1
    fi
fi

if ! systemctl stop kiddos-ui.service; then
    echo "ERROR: Could not stop KiddOS service."
    exit 1
fi
if systemctl is-active --quiet kiddos-ui.service; then
    echo "ERROR: KiddOS is still active; refusing to overwrite files."
    exit 1
fi

if ! cp -p "$BACKUP" "$TARGET"; then
    echo "ERROR: Could not restore executable backup."
    exit 1
fi
if ! chmod 755 "$TARGET"; then
    echo "ERROR: Could not set executable permissions on restored file."
    exit 1
fi

if [ "$HELPER_BACKUP" = "-" ]; then
    if ! rm -f "$HELPER_TARGET"; then
        echo "ERROR: Could not restore absent Wi-Fi helper state."
        exit 1
    fi
elif [ "$HELPER_BACKUP" != "__UNCHANGED__" ]; then
    if ! cp -p "$HELPER_BACKUP" "$HELPER_TARGET"; then
        echo "ERROR: Could not restore Wi-Fi helper backup."
        exit 1
    fi
fi

if [ "$CONFIG_BACKUP" = "-" ]; then
    if ! rm -f "$CONFIG_TARGET"; then
        echo "ERROR: Could not restore absent MPV config state."
        exit 1
    fi
elif ! cp -p "$CONFIG_BACKUP" "$CONFIG_TARGET"; then
    echo "ERROR: Could not restore MPV config backup."
    exit 1
fi

if [ "$EARLY_SCRIPT_BACKUP" = "-" ]; then
    if ! rm -f "$EARLY_SCRIPT_TARGET"; then
        echo "ERROR: Could not restore absent early-start script state."
        exit 1
    fi
elif [ "$EARLY_SCRIPT_BACKUP" != "__UNCHANGED__" ]; then
    if ! cp -p "$EARLY_SCRIPT_BACKUP" "$EARLY_SCRIPT_TARGET"; then
        echo "ERROR: Could not restore early-start script backup."
        exit 1
    fi
fi

if [ "$EARLY_UNIT_BACKUP" = "-" ]; then
    if ! rm -f "$EARLY_UNIT_TARGET"; then
        echo "ERROR: Could not restore absent early-start unit state."
        exit 1
    fi
elif [ "$EARLY_UNIT_BACKUP" != "__UNCHANGED__" ]; then
    if ! cp -p "$EARLY_UNIT_BACKUP" "$EARLY_UNIT_TARGET"; then
        echo "ERROR: Could not restore early-start unit backup."
        exit 1
    fi
fi

if [ "$ASSETS_BACKUP" = "-" ]; then
    if ! rm -rf "$ASSETS_TARGET"; then
        echo "ERROR: Could not restore absent UI asset directory state."
        exit 1
    fi
elif [ "$ASSETS_BACKUP" != "__UNCHANGED__" ]; then
    if ! rm -rf "$ASSETS_TARGET" || ! mv "$ASSETS_BACKUP" "$ASSETS_TARGET"; then
        echo "ERROR: Could not restore previous UI asset directory."
        exit 1
    fi
fi
if [ "$EARLY_UNIT_BACKUP" != "__UNCHANGED__" ]; then
    if ! systemctl daemon-reload; then
        echo "ERROR: systemd daemon-reload failed after restoring early-start unit."
        exit 1
    fi
fi

if [ "$RESTORE_PROFILES" -eq 1 ]; then
    if ! mkdir -p "$PROFILE_DIR"; then
        echo "ERROR: Could not create RetroArch profile directory."
        exit 1
    fi

    if [ "$GB_PROFILE_BACKUP" = "-" ]; then
        if ! rm -f "$GB_TARGET"; then
            echo "ERROR: Could not restore absent GB profile state."
            exit 1
        fi
    elif ! cp -p "$GB_PROFILE_BACKUP" "$GB_TARGET"; then
        echo "ERROR: Could not restore GB profile backup."
        exit 1
    fi

    if [ "$GBC_PROFILE_BACKUP" = "-" ]; then
        if ! rm -f "$GBC_TARGET"; then
            echo "ERROR: Could not restore absent GBC profile state."
            exit 1
        fi
    elif ! cp -p "$GBC_PROFILE_BACKUP" "$GBC_TARGET"; then
        echo "ERROR: Could not restore GBC profile backup."
        exit 1
    fi

    if [ "$JOY_PROFILE_BACKUP" = "-" ]; then
        if ! rm -f "$JOY_TARGET"; then
            echo "ERROR: Could not restore absent controller profile state."
            exit 1
        fi
    elif ! cp -p "$JOY_PROFILE_BACKUP" "$JOY_TARGET"; then
        echo "ERROR: Could not restore controller profile backup."
        exit 1
    fi
fi

if [ "$REMAP_BACKUP" = "-" ]; then
    if ! rm -f "$REMAP_TARGET"; then
        echo "ERROR: Could not restore absent Gambatte remap state."
        exit 1
    fi
elif [ "$REMAP_BACKUP" != "__UNCHANGED__" ]; then
    if ! cp -p "$REMAP_BACKUP" "$REMAP_TARGET"; then
        echo "ERROR: Could not restore Gambatte remap backup."
        exit 1
    fi
fi
if [ "$JOY_RUNTIME_BACKUP" = "-" ]; then
    if ! rm -f "$JOY_RUNTIME_TARGET"; then
        echo "ERROR: Could not restore absent runtime controller profile state."
        exit 1
    fi
elif [ "$JOY_RUNTIME_BACKUP" != "__UNCHANGED__" ]; then
    if ! cp -p "$JOY_RUNTIME_BACKUP" "$JOY_RUNTIME_TARGET"; then
        echo "ERROR: Could not restore runtime controller profile backup."
        exit 1
    fi
fi

echo "Files restored. Launching KiddOS..."
if ! systemd-run --quiet --no-block --service-type=exec \
    --unit=kiddos-ui \
    --property=Restart=on-failure \
    --property=RestartSec=2 \
    --setenv=HOME=/storage "$TARGET"; then
    echo "ERROR: Could not launch restored KiddOS."
    exit 1
fi

sleep 4
if systemctl is-active --quiet kiddos-ui.service; then
    echo "ROLLBACK SUCCESS: KiddOS is running."
    sha256sum "$TARGET"
    if [ -f "$CONFIG_TARGET" ]; then
        sha256sum "$CONFIG_TARGET"
    else
        echo "MPV config: absent (restored previous state)"
    fi
    if [ "$HELPER_BACKUP" != "__UNCHANGED__" ]; then
        if [ -f "$HELPER_TARGET" ]; then
            sha256sum "$HELPER_TARGET"
        else
            echo "Wi-Fi helper: absent (restored previous state)"
        fi
    fi
    if [ "$EARLY_SCRIPT_BACKUP" != "__UNCHANGED__" ]; then
        if [ -f "$EARLY_SCRIPT_TARGET" ]; then
            sha256sum "$EARLY_SCRIPT_TARGET"
        else
            echo "Early-start script: absent (restored previous state)"
        fi
    fi
    if [ "$EARLY_UNIT_BACKUP" != "__UNCHANGED__" ]; then
        if [ -f "$EARLY_UNIT_TARGET" ]; then
            sha256sum "$EARLY_UNIT_TARGET"
        else
            echo "Early-start unit: absent (restored previous state)"
        fi
    fi
    if [ "$RESTORE_PROFILES" -eq 1 ]; then
        for PROFILE in "$GB_TARGET" "$GBC_TARGET" "$JOY_TARGET"; do
            if [ -f "$PROFILE" ]; then
                sha256sum "$PROFILE"
            else
                echo "$PROFILE: absent (restored previous state)"
            fi
        done
    fi
    if [ "$REMAP_BACKUP" != "__UNCHANGED__" ]; then
        if [ -f "$REMAP_TARGET" ]; then sha256sum "$REMAP_TARGET"; else echo "Gambatte remap: absent (restored previous state)"; fi
    fi
    if [ "$JOY_RUNTIME_BACKUP" != "__UNCHANGED__" ]; then
        if [ -f "$JOY_RUNTIME_TARGET" ]; then sha256sum "$JOY_RUNTIME_TARGET"; else echo "Runtime controller profile: absent (restored previous state)"; fi
    fi
    exit 0
fi

echo "ERROR: Restored KiddOS is not active."
exit 1
REMOTE_SCRIPT
    return $?
}


audio_deploy_kiddos() {
    local SCRIPT_DIR PROJECT_ROOT LOCAL CONFIG_LOCAL
    local REMOTE TARGET STAGED BACKUP CONFIG_TARGET CONFIG_STAGED CONFIG_BACKUP
    local EXPECTED CONFIG_EXPECTED DEPLOY_ID STATUS

    SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)" || return 1
    PROJECT_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)" || return 1

    REMOTE="${KIDDOS_DEVICE:-}"
    if [[ -z "$REMOTE" ]]; then
        echo "ERROR: Set KIDDOS_DEVICE to the authorized root@device target before audio deployment." >&2
        return 2
    fi
    TARGET="/storage/roms/.kiddos/kiddos-ui"
    STAGED="${TARGET}.audio.new"
    CONFIG_LOCAL="$SCRIPT_DIR/alsa-output.conf"
    CONFIG_TARGET="/storage/.config/kiddos/alsa-output.conf"
    CONFIG_STAGED="${CONFIG_TARGET}.new"
    DEPLOY_ID="$(date +%Y%m%d-%H%M%S)"
    BACKUP="${TARGET}.pre-audio-deploy-${DEPLOY_ID}"
    CONFIG_BACKUP="${CONFIG_TARGET}.pre-audio-deploy-${DEPLOY_ID}"
    LOCAL="${KIDDOS_UI_BINARY:-$PROJECT_ROOT/../Build-Workspace/build/arm64/kiddos-ui}"

    if [[ ! -f "$LOCAL" || ! -x "$LOCAL" ]]; then
        echo "ERROR: Built KiddOS executable is missing or not executable: $LOCAL"
        return 1
    fi
    if [[ ! -f "$CONFIG_LOCAL" ]]; then
        echo "ERROR: ALSA dmix config is missing: $CONFIG_LOCAL"
        return 1
    fi
    for command_name in ssh scp sha256sum file; do
        if ! command -v "$command_name" >/dev/null 2>&1; then
            echo "ERROR: Required command not found: $command_name"
            return 1
        fi
    done

    EXPECTED="$(sha256sum "$LOCAL" | cut -d ' ' -f 1)"
    CONFIG_EXPECTED="$(sha256sum "$CONFIG_LOCAL" | cut -d ' ' -f 1)"

    echo "===== AUDIO-ONLY DEPLOYMENT ====="
    file "$LOCAL"
    echo "Executable SHA-256: $EXPECTED"
    echo "ALSA config SHA-256: $CONFIG_EXPECTED"
    echo "Device: $REMOTE"

    if ! ssh "$REMOTE" "mkdir -p /storage/roms/.kiddos /storage/.config/kiddos && rm -f '$STAGED' '$CONFIG_STAGED'"; then
        echo "ERROR: Could not prepare remote staging directories."
        return 1
    fi

    if ! scp -q "$LOCAL" "$REMOTE:$STAGED"; then
        echo "ERROR: Executable transfer failed."
        return 1
    fi
    if ! scp -q "$CONFIG_LOCAL" "$REMOTE:$CONFIG_STAGED"; then
        echo "ERROR: ALSA config transfer failed."
        return 1
    fi

    ssh "$REMOTE" sh -s -- \
        "$TARGET" "$STAGED" "$BACKUP" "$EXPECTED" \
        "$CONFIG_TARGET" "$CONFIG_STAGED" "$CONFIG_BACKUP" "$CONFIG_EXPECTED" <<'REMOTE_AUDIO_SCRIPT'
TARGET="$1"
STAGED="$2"
BACKUP="$3"
EXPECTED="$4"
CONFIG_TARGET="$5"
CONFIG_STAGED="$6"
CONFIG_BACKUP="$7"
CONFIG_EXPECTED="$8"
UNIT="kiddos-ui"
EXECUTABLE_HAD_BACKUP=0
CONFIG_HAD_BACKUP=0

launch_kiddos() {
    systemd-run --quiet --no-block --service-type=exec \
        --unit="$UNIT" \
        --property=Restart=on-failure \
        --property=RestartSec=2 \
        --setenv=HOME=/storage "$TARGET"
}

restore_audio_files() {
    echo "Attempting audio deployment rollback..."
    systemctl stop "$UNIT.service" || {
        echo "CRITICAL: Could not stop KiddOS for rollback."
        return 1
    }

    if [ "$EXECUTABLE_HAD_BACKUP" -eq 1 ]; then
        cp -p "$BACKUP" "$TARGET" || {
            echo "CRITICAL: Could not restore executable backup: $BACKUP"
            return 1
        }
    else
        rm -f "$TARGET" || return 1
    fi

    if [ "$CONFIG_HAD_BACKUP" -eq 1 ]; then
        cp -p "$CONFIG_BACKUP" "$CONFIG_TARGET" || {
            echo "CRITICAL: Could not restore ALSA config backup: $CONFIG_BACKUP"
            return 1
        }
    else
        rm -f "$CONFIG_TARGET" || return 1
    fi

    echo "Previous executable and ALSA config states restored."
    if launch_kiddos; then
        sleep 4
        if systemctl is-active --quiet "$UNIT.service"; then
            echo "ROLLBACK SUCCESS: Previous KiddOS is running."
            sha256sum "$TARGET"
            [ -f "$CONFIG_TARGET" ] && sha256sum "$CONFIG_TARGET" || true
            return 0
        fi
    fi

    echo "CRITICAL: Previous KiddOS could not be relaunched."
    return 1
}

if [ ! -f "$STAGED" ] ||
   [ "$(sha256sum "$STAGED" | cut -d ' ' -f 1)" != "$EXPECTED" ]; then
    echo "ERROR: Staged executable is missing or failed checksum verification."
    exit 1
fi
if ! chmod 755 "$STAGED"; then
    echo "ERROR: Could not set staged executable permissions."
    exit 1
fi
if [ ! -f "$CONFIG_STAGED" ] ||
   [ "$(sha256sum "$CONFIG_STAGED" | cut -d ' ' -f 1)" != "$CONFIG_EXPECTED" ]; then
    echo "ERROR: Staged ALSA config is missing or failed checksum verification."
    exit 1
fi
if [ -e "$BACKUP" ] || [ -e "$CONFIG_BACKUP" ]; then
    echo "ERROR: A timestamped backup path already exists; refusing deployment."
    exit 1
fi

echo "Both staged files passed checksum verification."

if [ -e "$TARGET" ]; then
    cp -p "$TARGET" "$BACKUP" || {
        echo "ERROR: Could not back up existing executable."
        exit 1
    }
    EXECUTABLE_HAD_BACKUP=1
    echo "Executable backup: $BACKUP"
else
    echo "Executable backup: - (no previous executable)"
fi

if [ -e "$CONFIG_TARGET" ]; then
    cp -p "$CONFIG_TARGET" "$CONFIG_BACKUP" || {
        echo "ERROR: Could not back up existing ALSA config."
        exit 1
    }
    CONFIG_HAD_BACKUP=1
    echo "ALSA config backup: $CONFIG_BACKUP"
else
    echo "ALSA config backup: - (first install)"
fi

if ! systemctl stop "$UNIT.service"; then
    echo "ERROR: Could not stop existing KiddOS service."
    exit 1
fi
if systemctl is-active --quiet "$UNIT.service"; then
    echo "ERROR: KiddOS service is still active; refusing to replace files."
    exit 1
fi

if ! mv "$STAGED" "$TARGET" || ! chmod 755 "$TARGET"; then
    echo "ERROR: Could not install the new executable."
    restore_audio_files
    exit 1
fi

if ! mv "$CONFIG_STAGED" "$CONFIG_TARGET" || ! chmod 644 "$CONFIG_TARGET"; then
    echo "ERROR: Could not install the ALSA dmix config."
    restore_audio_files
    exit 1
fi

if launch_kiddos; then
    sleep 4
    if systemctl is-active --quiet "$UNIT.service"; then
        echo "AUDIO DEPLOY SUCCESS: KiddOS is running."
        sha256sum "$TARGET" "$CONFIG_TARGET"
        if [ "$EXECUTABLE_HAD_BACKUP" -eq 1 ]; then
            echo "Executable backup: $BACKUP"
        else
            echo "Executable backup: - (no previous executable)"
        fi
        if [ "$CONFIG_HAD_BACKUP" -eq 1 ]; then
            echo "ALSA config backup: $CONFIG_BACKUP"
        else
            echo "ALSA config backup: - (first install)"
        fi
        exit 0
    fi
fi

echo "ERROR: KiddOS failed to remain active after audio deployment."
restore_audio_files
exit 1
REMOTE_AUDIO_SCRIPT
    STATUS=$?

    if [[ "$STATUS" -eq 0 ]]; then
        echo
        echo "AUDIO DEPLOYMENT SUCCESS."
    else
        echo
        echo "AUDIO DEPLOYMENT FAILED (remote status $STATUS)."
    fi
    return "$STATUS"
}


hardware_deploy_kiddos() {
    local REMOTE LOCAL EXPECTED ACTUAL DEPLOY_ID STAGED BACKUP
    REMOTE="${KIDDOS_DEVICE:-}"
    if [[ -z "$REMOTE" ]]; then
        echo "ERROR: Set KIDDOS_DEVICE to the authorized root@device target before hardware-service deployment." >&2
        return 2
    fi
    LOCAL="${KIDDOS_HARDWARE_BINARY:-$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)/device/hardware-service/build/retropixel-server}"
    DEPLOY_ID="$(date +%Y%m%d-%H%M%S)"
    STAGED="/storage/.config/kiddos/retropixel-server.new-${DEPLOY_ID}"
    BACKUP="/storage/.config/kiddos/retropixel-server.pre-deploy-${DEPLOY_ID}"

    if [[ ! -f "$LOCAL" ]]; then
        echo "ERROR: Hardware service binary not found: $LOCAL"
        echo "Build it first with: make -C device/hardware-service, or set KIDDOS_HARDWARE_BINARY to a verified ARM64 build."
        return 1
    fi

    if ! file "$LOCAL" | grep -q 'ELF 64-bit LSB.*ARM aarch64'; then
        echo "ERROR: Hardware service is not an ARM64 executable."
        return 1
    fi

    EXPECTED="$(sha256sum "$LOCAL" | cut -d ' ' -f 1)"
    echo "===== HARDWARE SERVICE DEPLOYMENT ====="
    echo "Device: $REMOTE"
    echo "SHA-256: $EXPECTED"

    if ! ssh "$REMOTE" \
        "systemctl is-active --quiet kiddos-hardware.service && test -x /storage/.config/kiddos/retropixel-server"; then
        echo "ERROR: Existing hardware service is not active or executable."
        return 1
    fi

    if ! scp -q "$LOCAL" "$REMOTE:$STAGED"; then
        echo "ERROR: Hardware service transfer failed."
        return 1
    fi

    ACTUAL="$(ssh "$REMOTE" "sha256sum '$STAGED' | cut -d ' ' -f 1")"
    if [[ "$ACTUAL" != "$EXPECTED" ]]; then
        echo "ERROR: Transferred binary checksum mismatch."
        ssh "$REMOTE" "rm -f '$STAGED'"
        return 1
    fi

    ssh "$REMOTE" sh -s -- "$STAGED" "$BACKUP" "$EXPECTED" <<'REMOTE_SCRIPT'
STAGED="$1"
BACKUP="$2"
EXPECTED="$3"
TARGET="/storage/.config/kiddos/retropixel-server"

rollback_hardware() {
    echo "Attempting hardware service rollback..."
    if ! cp -p "$BACKUP" "$TARGET"; then
        echo "CRITICAL: Could not restore the previous binary."
        return 1
    fi

    if ! systemctl restart kiddos-hardware.service; then
        echo "CRITICAL: Could not restart restored hardware service."
        return 1
    fi

    sleep 4
    if systemctl is-active --quiet kiddos-hardware.service; then
        echo "HARDWARE ROLLBACK SUCCESS."
        return 0
    fi

    echo "CRITICAL: Restored service is not active."
    return 1
}

if ! cp -p "$TARGET" "$BACKUP"; then
    echo "ERROR: Could not back up existing hardware service."
    rm -f "$STAGED"
    exit 1
fi
echo "Backup created: $BACKUP"

if ! mv -f "$STAGED" "$TARGET" || ! chmod 755 "$TARGET"; then
    echo "ERROR: Could not install new hardware service."
    rollback_hardware
    exit 1
fi

ACTUAL="$(sha256sum "$TARGET" | cut -d ' ' -f 1)"
if [ "$ACTUAL" != "$EXPECTED" ]; then
    echo "ERROR: Installed binary checksum mismatch."
    rollback_hardware
    exit 1
fi

if ! systemctl restart kiddos-hardware.service; then
    echo "ERROR: Could not restart updated hardware service."
    rollback_hardware
    exit 1
fi

sleep 4
if ! systemctl is-active --quiet kiddos-hardware.service; then
    echo "ERROR: Updated service did not remain active."
    rollback_hardware
    exit 1
fi

echo "HARDWARE DEPLOYMENT SUCCESS."
echo "Installed SHA-256: $ACTUAL"
echo "Rollback backup: $BACKUP"
REMOTE_SCRIPT
}


send_file_kiddos() {
    local SOURCE DEST_DIR REMOTE NAME EXPECTED WORK CHUNK REMOTE_DIR ACTUAL
    SOURCE="${1:-}"
    DEST_DIR="${2:-/tmp}"
    REMOTE="${KIDDOS_DEVICE:-}"
    if [[ -z "$REMOTE" ]]; then
        echo "ERROR: Set KIDDOS_DEVICE to the authorized root@device target before file transfer." >&2
        return 2
    fi

    if [[ -z "$SOURCE" || ! -f "$SOURCE" ]]; then
        echo "Usage: $0 send LOCAL_FILE [REMOTE_DIRECTORY]"
        return 1
    fi
    if [[ "$DEST_DIR" != /* ]]; then
        echo "ERROR: Remote directory must be an absolute path."
        return 1
    fi

    NAME="$(basename -- "$SOURCE")"
    EXPECTED="$(sha256sum "$SOURCE" | cut -d ' ' -f 1)"
    WORK="$(mktemp -d)" || return 1
    REMOTE_DIR="/tmp/kiddos-send-${$}-$(date +%s)"

    cleanup_send() {
        ssh "$REMOTE" sh -s -- "$REMOTE_DIR" <<'REMOTE_CLEAN' >/dev/null 2>&1 || true
rm -rf "$1"
REMOTE_CLEAN
        rm -rf "$WORK"
    }

    echo "Sending $SOURCE to $REMOTE:$DEST_DIR/$NAME"
    if ! split -b 24000 -d -a 3 "$SOURCE" "$WORK/chunk-"; then
        rm -rf "$WORK"
        return 1
    fi

    if ! ssh "$REMOTE" sh -s -- "$REMOTE_DIR" <<'REMOTE_PREP'
mkdir -p "$1/parts"
REMOTE_PREP
    then
        rm -rf "$WORK"
        return 1
    fi

    for CHUNK in "$WORK"/chunk-*; do
        echo "Sending $(basename "$CHUNK")"
        if ! scp -q "$CHUNK" "$REMOTE:$REMOTE_DIR/parts/"; then
            echo "ERROR: Chunk transfer failed."
            cleanup_send
            return 1
        fi
    done

    ACTUAL="$(ssh "$REMOTE" sh -s -- "$REMOTE_DIR" "$DEST_DIR" "$NAME" "$EXPECTED" <<'REMOTE_INSTALL'
STAGE="$1"
DIR="$2"
NAME="$3"
EXPECTED="$4"
TMP="$STAGE/payload"
TARGET="$DIR/$NAME"

cat "$STAGE"/parts/chunk-* > "$TMP" || exit 1
GOT="$(sha256sum "$TMP" | cut -d ' ' -f 1)"
[ "$GOT" = "$EXPECTED" ] || exit 1
mkdir -p "$DIR" || exit 1
mv -f "$TMP" "$TARGET" || exit 1
chmod 755 "$TARGET" || exit 1
GOT="$(sha256sum "$TARGET" | cut -d ' ' -f 1)"
[ "$GOT" = "$EXPECTED" ] || exit 1
printf '%s\n' "$GOT"
REMOTE_INSTALL
)"
    if [[ $? -ne 0 || "$ACTUAL" != "$EXPECTED" ]]; then
        echo "ERROR: Remote assembly or checksum verification failed."
        cleanup_send
        return 1
    fi

    cleanup_send
    echo "TRANSFER SUCCESS: $REMOTE:$DEST_DIR/$NAME"
    echo "SHA-256: $ACTUAL"
}

case "${1:-}" in
    send)
        send_file_kiddos "${2:-}" "${3:-/tmp}"
        ;;

    hardware-deploy)
        hardware_deploy_kiddos
        ;;
    deploy)
        case "${2:-incremental}" in
            incremental|--incremental)
                deploy_kiddos incremental
                ;;
            full|--full)
                deploy_kiddos full
                ;;
            *)
                echo "Usage: $0 deploy [--full]"
                false
                ;;
        esac
        ;;
    audio-deploy)
        audio_deploy_kiddos
        ;;
    rollback)
        rollback_kiddos "${2:-}" "${3:-}" "${4:-}" "${5:-}" "${6:-}" "${7:-}" "${8:-}" "${9:-}" "${10:-}" "${11:-}" "${12:-}"
        ;;
    *)
        echo "Usage: $0 [deploy [--full] | hardware-deploy | rollback EXECUTABLE_BACKUP MPV_CONFIG_BACKUP|- [GB_PROFILE_BACKUP|__UNCHANGED__|- GBC_PROFILE_BACKUP|__UNCHANGED__|- CONTROLLER_PROFILE_BACKUP|__UNCHANGED__|- [WIFI_HELPER_BACKUP|- [EARLY_SCRIPT_BACKUP|- [EARLY_UNIT_BACKUP|- [UI_ASSETS_BACKUP|__UNCHANGED__|- [GAMBATTE_REMAP_BACKUP|__UNCHANGED__|- [RUNTIME_CONTROLLER_PROFILE_BACKUP|__UNCHANGED__|-]]]]]]]]"
        false
        ;;
esac
