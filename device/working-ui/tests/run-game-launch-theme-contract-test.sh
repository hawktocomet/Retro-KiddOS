#!/usr/bin/env bash
set -euo pipefail

test_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
source="$test_dir/../app/Application.cpp"

snapshot_line="$(grep -nF 'const KiddosThemePalette gameLaunchTheme = ui.palette;' "$source" | cut -d: -f1)"
close_line="$(grep -nF 'closeUI(ui);' "$source" | tail -n 1 | cut -d: -f1)"
launch_line="$(grep -nF 'KiddosServices::launchGame(' "$source" | cut -d: -f1)"

[[ -n "$snapshot_line" && -n "$close_line" && -n "$launch_line" ]] || {
    echo "FAIL: game launch must capture the current theme palette." >&2
    exit 1
}
(( snapshot_line < close_line && close_line < launch_line )) || {
    echo "FAIL: capture the game theme before UI teardown." >&2
    exit 1
}
sed -n "${launch_line},$((launch_line + 4))p" "$source" |
    grep -Fq 'selectHoldMonitor, gameLaunchTheme' || {
        echo "FAIL: pass the captured theme into the gameplay overlay renderer." >&2
        exit 1
    }

echo "PASS: game overlay receives the active theme captured before UI teardown"
