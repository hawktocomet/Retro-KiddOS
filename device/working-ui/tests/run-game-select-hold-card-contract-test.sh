#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../../.." && pwd)"
launcher="$root/device/working-ui/services/GameLauncher.cpp"
state="$root/device/working-ui/ui/GameplaySelectHoldCard.hpp"
grep -Fq 'selectHoldCard.update(' "$launcher"
grep -Fq 'holdOverlayVisible, progress' "$launcher"
grep -Fq 'publishGameplaySelectHoldCard(controlCard, progress' "$launcher"
grep -Fq 'GameplaySelectHoldCardAction::Clear' "$launcher"
grep -Fq 'fallback=retroarch-overlay-sequence' "$launcher"
grep -Fq 'kSelectHoldOverlayLabel' "$launcher"
grep -Fq 'GameplaySelectHoldCardAction' "$state"
"$root/device/working-ui/tests/run-select-hold-policy-tests.sh"
echo 'PASS: gameplay Select hold uses immediate system-card reset with RetroArch fallback'
