#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
TEMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TEMP_DIR"' EXIT

"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -pthread \
    -I"$SCRIPT_DIR/.." \
    "$SCRIPT_DIR/player_registration_udp_test.cpp" \
    "$SCRIPT_DIR/../services/PlayerRegistrationUdp.cpp" \
    "$SCRIPT_DIR/../services/PlayerRegistrationHandler.cpp" \
    "$SCRIPT_DIR/../services/PlayerRegistrationProtocol.cpp" \
    "$SCRIPT_DIR/../services/PlayerAddressAllocator.cpp" \
    -o "$TEMP_DIR/player-registration-udp-test"

"$TEMP_DIR/player-registration-udp-test"
