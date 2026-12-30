#!/usr/bin/env bash
set -euo pipefail
script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
g++ -std=c++17 -Wall -Wextra -Werror \
    "$script_dir/runtime_paths_test.cpp" -o "$tmp/runtime-paths-test"
"$tmp/runtime-paths-test"
echo 'PASS: immutable SYSTEM UI assets resolve by default and only validated overrides are selected'
