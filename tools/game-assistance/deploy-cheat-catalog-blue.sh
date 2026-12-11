#!/usr/bin/env bash
set -euo pipefail

remote="${KIDDOS_DEVICE:-}"
script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
project_root="$(cd -- "$script_dir/../.." && pwd)"
ui_dir="$project_root/device/working-ui"
bundle_root="$ui_dir/cheat-data"
trust_header="$ui_dir/services/GameAssistanceCatalogTrust.hpp"
validator="$script_dir/validate-cheat-catalog.py"
runtime_deployer="$ui_dir/deploy-kiddos-runtime-blue.sh"
binary="${KIDDOS_UI_BINARY:-$project_root/../Build-Workspace/build/arm64/kiddos-ui}"

[[ "$remote" == "kiddos-blue" ]] || {
    echo "Set KIDDOS_DEVICE=kiddos-blue; this catalog deployment is Blue-only." >&2
    exit 2
}
[[ -x "$binary" ]] && file "$binary" | grep -q 'ELF 64-bit LSB.*ARM aarch64' || {
    echo "Expected the cross-compiled ARM64 KiddOS executable: $binary" >&2
    exit 2
}
[[ -f "$runtime_deployer" && -f "$trust_header" ]] || {
    echo "The authorized persistent runtime deployer or catalog trust header is missing." >&2
    exit 2
}

catalog_relative="$(sed -n 's/.*kCatalogDirectory\[\] = "\(catalogs\/[0-9a-f]\{64\}\)";.*/\1/p' "$trust_header")"
[[ "$catalog_relative" =~ ^catalogs/[0-9a-f]{64}$ ]] || {
    echo "Invalid compiled catalog directory in trust header." >&2; exit 2;
}
catalog_id="${catalog_relative#catalogs/}"
bundle="$bundle_root/$catalog_relative"
python3 "$validator" "$bundle" --trust-header "$trust_header"

work="$(mktemp -d)"
control_path="${KIDDOS_SSH_CONTROL_PATH:-$work/ssh-%C}"
ssh_options=(-o ControlMaster=auto -o ControlPersist=90 -o "ControlPath=$control_path" -o ConnectTimeout=10)
cleanup() {
    if [[ -z "${KIDDOS_SSH_CONTROL_PATH:-}" ]]; then
        ssh "${ssh_options[@]}" -O exit "$remote" >/dev/null 2>&1 || true
    fi
    rm -rf -- "$work"
}
trap cleanup EXIT
ssh_device() { ssh "${ssh_options[@]}" "$remote" "$@"; }

destination="/storage/roms/.kiddos/cheat-data/$catalog_relative"
catalog_sha="$(cat "$bundle/catalog.sha256")"
blob_sha="$(cat "$bundle/cheats.sha256")"
catalog_sidecar_sha="$(sha256sum "$bundle/catalog.sha256" | awk '{print $1}')"
blob_sidecar_sha="$(sha256sum "$bundle/cheats.sha256" | awk '{print $1}')"
license_sha="$(sha256sum "$bundle/LICENSE" | awk '{print $1}')"
notice_sha="$(sha256sum "$bundle/NOTICE.md" | awk '{print $1}')"
catalog_bytes="$(stat -c '%s' "$bundle/catalog.tsv")"
blob_bytes="$(stat -c '%s' "$bundle/cheats.bin")"
package_bytes="$(du -sb "$bundle" | awk '{print $1}')"
ui_sha="$(sha256sum "$binary" | awk '{print $1}')"

echo "===== BLUE PINNED CHEAT CATALOG PREFLIGHT ====="
echo "Device: $remote"
echo "Catalog: $catalog_id"
echo "Catalog SHA-256: $catalog_sha"
echo "Cheat blob SHA-256: $blob_sha"
echo "Catalog/blob bytes: $catalog_bytes / $blob_bytes"
echo "Package bytes: $package_bytes"
echo "UI SHA-256: $ui_sha"

ssh_device sh -s -- "$destination" "$package_bytes" <<'REMOTE_PREFLIGHT'
set -eu
DEST=$1
PACKAGE_BYTES=$2
grep -q '[[:space:]]/storage/roms[[:space:]]' /proc/mounts || {
    echo 'GAMES filesystem is not mounted at /storage/roms' >&2; exit 1;
}
systemctl is-active --quiet kiddos-home.service || {
    echo 'KiddOS Home is not active' >&2; exit 1;
}
systemctl is-active --quiet kiddos-runtime-integrity.service || {
    echo 'Runtime integrity service is not active' >&2; exit 1;
}
systemctl is-active --quiet kiddos-hardware.service || {
    echo 'Hardware service is not active' >&2; exit 1;
}
FREE_KIB=$(df -Pk /storage/roms | awk 'NR == 2 { print $4 }')
NEEDED_KIB=$(( (PACKAGE_BYTES + 1048576 + 1023) / 1024 ))
[ -n "$FREE_KIB" ] && [ "$FREE_KIB" -gt "$NEEDED_KIB" ] || {
    echo "Insufficient GAMES space: free=${FREE_KIB:-unknown} KiB required>$NEEDED_KIB KiB" >&2
    exit 1
}
if [ -e "$DEST" ]; then
    [ -d "$DEST" ] || { echo 'Catalog destination exists but is not a directory' >&2; exit 1; }
    echo 'CATALOG_DESTINATION=EXISTS'
else
    echo 'CATALOG_DESTINATION=ABSENT'
fi
REMOTE_PREFLIGHT

ssh_device sh -s -- "$destination" "$catalog_sha" "$blob_sha" \
    "$catalog_sidecar_sha" "$blob_sidecar_sha" "$license_sha" "$notice_sha" \
    > "$work/existing-state" <<'REMOTE_EXISTING'
set -eu
DEST=$1
EXPECTED_CATALOG=$2
EXPECTED_BLOB=$3
EXPECTED_SIDECAR_CATALOG=$4
EXPECTED_SIDECAR_BLOB=$5
EXPECTED_LICENSE=$6
EXPECTED_NOTICE=$7
if [ ! -d "$DEST" ]; then echo NO; exit 0; fi
CATALOG=$(sha256sum "$DEST/catalog.tsv" | awk 'NR == 1 { print $1 }')
BLOB=$(sha256sum "$DEST/cheats.bin" | awk 'NR == 1 { print $1 }')
[ "$(sha256sum "$DEST/catalog.sha256" | awk 'NR == 1 { print $1 }')" = "$EXPECTED_SIDECAR_CATALOG" ] &&
[ "$(sha256sum "$DEST/cheats.sha256" | awk 'NR == 1 { print $1 }')" = "$EXPECTED_SIDECAR_BLOB" ] &&
[ "$(sha256sum "$DEST/LICENSE" | awk 'NR == 1 { print $1 }')" = "$EXPECTED_LICENSE" ] &&
[ "$(sha256sum "$DEST/NOTICE.md" | awk 'NR == 1 { print $1 }')" = "$EXPECTED_NOTICE" ] &&
[ "$CATALOG" = "$EXPECTED_CATALOG" ] && [ "$BLOB" = "$EXPECTED_BLOB" ] || {
    echo 'Existing catalog directory has unexpected content' >&2; exit 1;
}
echo YES
REMOTE_EXISTING
existing="$(cat "$work/existing-state")"

if [[ "$existing" == YES ]]; then
    echo "The pinned catalog already exists and matches its expected hashes."
else
    stage="${destination}.stage-$$"
    ssh_device mkdir -p "$(dirname "$destination")"
    ssh_device mkdir -m 700 "$stage"
    if ! tar -C "$bundle" -cf - catalog.tsv cheats.bin catalog.sha256 cheats.sha256 LICENSE NOTICE.md |
            gzip -1 |
            ssh "${ssh_options[@]}" "$remote" "gzip -dc | tar -xf - -C '$stage'"; then
        ssh_device sh -s -- "$stage" >/dev/null 2>&1 <<'REMOTE_CLEANUP' || true
STAGE=$1
for name in catalog.tsv cheats.bin catalog.sha256 cheats.sha256 LICENSE NOTICE.md; do
    rm -f -- "$STAGE/$name"
done
rmdir "$STAGE" 2>/dev/null || true
REMOTE_CLEANUP
        echo "Catalog transfer failed; the active executable remains unchanged." >&2
        exit 1
    fi
    ssh_device sh -s -- "$stage" "$catalog_sha" "$blob_sha" "$catalog_bytes" "$blob_bytes" <<'REMOTE_VALIDATE'
set -eu
STAGE=$1
EXPECTED_CATALOG=$2
EXPECTED_BLOB=$3
EXPECTED_CATALOG_BYTES=$4
EXPECTED_BLOB_BYTES=$5
CATALOG=$(sha256sum "$STAGE/catalog.tsv" | awk 'NR == 1 { print $1 }')
BLOB=$(sha256sum "$STAGE/cheats.bin" | awk 'NR == 1 { print $1 }')
[ "$CATALOG" = "$EXPECTED_CATALOG" ] || { echo 'Catalog SHA-256 mismatch' >&2; exit 1; }
[ "$BLOB" = "$EXPECTED_BLOB" ] || { echo 'Cheat blob SHA-256 mismatch' >&2; exit 1; }
[ "$(wc -c < "$STAGE/catalog.tsv")" -eq "$EXPECTED_CATALOG_BYTES" ] || {
    echo 'Catalog byte size mismatch' >&2; exit 1;
}
[ "$(wc -c < "$STAGE/cheats.bin")" -eq "$EXPECTED_BLOB_BYTES" ] || {
    echo 'Cheat blob byte size mismatch' >&2; exit 1;
}
chmod 0644 "$STAGE"/*
chmod 0755 "$STAGE"
REMOTE_VALIDATE
    ssh_device sh -s -- "$stage" "$destination" <<'REMOTE_PROMOTE'
set -eu
STAGE=$1
DEST=$2
[ ! -e "$DEST" ] || { echo 'Catalog destination appeared during transfer' >&2; exit 1; }
mv "$STAGE" "$DEST"
REMOTE_PROMOTE
fi

# Catalog data is application data under GAMES, not a runtime override. The
# new executable authorizes it through the compiled catalog digest and checks
# each selected CHT block. The executable itself is changed only by the
# existing transactional, integrity-validated runtime updater.
KIDDOS_DEVICE="$remote" KIDDOS_UI_BINARY="$binary" \
    bash "$runtime_deployer"

installed_ui="$(ssh_device sha256sum /storage/roms/.kiddos/kiddos-ui | awk '{print $1}')"
[[ "$installed_ui" == "$ui_sha" ]] || {
    echo "Installed UI hash mismatch: expected=$ui_sha observed=$installed_ui" >&2
    exit 1
}
ssh_device sh -s -- "$destination" "$catalog_sha" "$blob_sha" \
    "$catalog_sidecar_sha" "$blob_sidecar_sha" "$license_sha" "$notice_sha" <<'REMOTE_HEALTH'
set -eu
DEST=$1
EXPECTED_CATALOG=$2
EXPECTED_BLOB=$3
EXPECTED_SIDECAR_CATALOG=$4
EXPECTED_SIDECAR_BLOB=$5
EXPECTED_LICENSE=$6
EXPECTED_NOTICE=$7
[ "$(sha256sum "$DEST/catalog.tsv" | awk 'NR == 1 { print $1 }')" = "$EXPECTED_CATALOG" ] || exit 1
[ "$(sha256sum "$DEST/cheats.bin" | awk 'NR == 1 { print $1 }')" = "$EXPECTED_BLOB" ] || exit 1
[ "$(sha256sum "$DEST/catalog.sha256" | awk 'NR == 1 { print $1 }')" = "$EXPECTED_SIDECAR_CATALOG" ] || exit 1
[ "$(sha256sum "$DEST/cheats.sha256" | awk 'NR == 1 { print $1 }')" = "$EXPECTED_SIDECAR_BLOB" ] || exit 1
[ "$(sha256sum "$DEST/LICENSE" | awk 'NR == 1 { print $1 }')" = "$EXPECTED_LICENSE" ] || exit 1
[ "$(sha256sum "$DEST/NOTICE.md" | awk 'NR == 1 { print $1 }')" = "$EXPECTED_NOTICE" ] || exit 1
systemctl is-active --quiet kiddos-home.service
systemctl is-active --quiet kiddos-runtime-integrity.service
systemctl is-active --quiet kiddos-hardware.service
grep -q '[[:space:]]/storage/roms[[:space:]]' /proc/mounts
echo 'Catalog checksums, Home, runtime integrity, hardware service and GAMES mount verified.'
REMOTE_HEALTH

echo "Blue catalog data and matching UI deployment completed."
echo "Catalog SHA-256: $catalog_sha"
echo "Cheat blob SHA-256: $blob_sha"
echo "UI SHA-256: $installed_ui"
