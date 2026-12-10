#!/usr/bin/env bash
set -Eeuo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd -- "$SCRIPT_DIR/../.." && pwd)"
if [[ $# -eq 0 ]]; then
    set -- "$ROOT/build/factory-release/20261207-kiddos-owned-boot"
fi
exec python3 "$SCRIPT_DIR/build-owned-boot.py" "$@"
