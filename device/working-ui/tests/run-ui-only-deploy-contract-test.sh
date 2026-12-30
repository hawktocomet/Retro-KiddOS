#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 hawktocomet
set -euo pipefail

ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../../.." && pwd)"
SCRIPT="$ROOT/device/working-ui/deploy-kiddos-ui-incremental.sh"
bash -n "$SCRIPT"

if KIDDOS_UI_ONLY=invalid bash "$SCRIPT" incremental >/dev/null 2>&1; then
    echo 'FAIL: invalid KIDDOS_UI_ONLY value was accepted' >&2
    exit 1
fi

python3 - "$SCRIPT" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()

def require(condition, description):
    if not condition:
        raise SystemExit(f"FAIL: {description}")
    print(f"PASS: {description}")

require('file_ids=(ui)' in source,
        "UI-only mode stages only the frontend binary")
require('UI_SERVICE_UNIT="$4"' in source and
        'systemctl stop "$UI_SERVICE_UNIT"' in source and
        'systemctl start "$UI_SERVICE_UNIT"' in source,
        "named KiddOS Home unit is stopped, restarted and verified")
require('systemd-run --quiet --no-block' in source,
        "legacy transient-service deployment remains available")
PY
