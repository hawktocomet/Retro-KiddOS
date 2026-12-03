#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 hawktocomet
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
TEMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TEMP_DIR"' EXIT

CXX="${CXX:-g++}"
"$CXX" -std=c++17 -Wall -Wextra -Werror -pthread -I"$SCRIPT_DIR/.." \
    "$SCRIPT_DIR/multiplayer_workflow_test.cpp" \
    "$SCRIPT_DIR/../services/MultiplayerWorkflow.cpp" \
    "$SCRIPT_DIR/../services/MultiplayerLauncher.cpp" \
    "$SCRIPT_DIR/../services/MultiplayerSession.cpp" \
    "$SCRIPT_DIR/../services/MultiplayerWifiOwnership.cpp" \
    "$SCRIPT_DIR/../services/MultiplayerNetwork.cpp" \
    "$SCRIPT_DIR/../services/MultiplayerCatalog.cpp" \
    "$SCRIPT_DIR/../services/MultiplayerInventory.cpp" \
    "$SCRIPT_DIR/../services/PlayerAddressAllocator.cpp" \
    "$SCRIPT_DIR/../services/PlayerRegistrationProtocol.cpp" \
    "$SCRIPT_DIR/../services/PlayerRegistrationHandler.cpp" \
    "$SCRIPT_DIR/../services/PlayerRegistrationUdp.cpp" \
    -o "$TEMP_DIR/multiplayer-workflow-test"
"$TEMP_DIR/multiplayer-workflow-test"
