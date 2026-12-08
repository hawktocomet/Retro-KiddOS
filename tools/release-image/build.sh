#!/usr/bin/env bash
set -Eeuo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd -- "$SCRIPT_DIR/../.." && pwd)"
OUTPUT="${1:-$ROOT/build/factory-release/20261207-kiddos-owned-boot}"
exec python3 "$SCRIPT_DIR/build-owned-boot.py" "$OUTPUT"
