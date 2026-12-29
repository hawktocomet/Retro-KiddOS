#!/usr/bin/env bash
set -euo pipefail
here="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
out="${1:-/tmp/libkiddos-system-overlay.so}"
"${CC:-aarch64-linux-gnu-gcc}" -std=c11 -Os -Wall -Wextra -Werror \
  -fPIC -shared "$here/kiddos-system-overlay.c" -o "$out" -ldl -pthread
readelf -h "$out" | grep -E 'Machine:|Type:'
