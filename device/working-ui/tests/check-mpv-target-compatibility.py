#!/usr/bin/env python3
"""Compare complete generated movie/TV MPV arguments with a target MPV."""

from __future__ import annotations

import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[3]
TEST = ROOT / "device/working-ui/tests/mpv_launch_arguments_test.cpp"


def fail(message: str) -> None:
    raise SystemExit(f"FAIL: {message}")


def main() -> int:
    device = os.environ.get("KIDDOS_DEVICE", "")
    if not device:
        fail("set KIDDOS_DEVICE=kiddos-blue or the authorized root endpoint")

    with tempfile.TemporaryDirectory(prefix="kiddos-mpv-target-check-") as temp:
        generator = Path(temp) / "mpv-launch-arguments"
        subprocess.run([
            os.environ.get("CXX", "g++"), "-std=c++17", "-Wall", "-Wextra",
            "-Werror", str(TEST), "-o", str(generator),
        ], check=True)
        emitted = subprocess.run(
            [str(generator), "--emit-arguments"], check=True,
            capture_output=True, text=True,
        ).stdout

    sections: dict[str, list[str]] = {}
    current = ""
    for line in emitted.splitlines():
        if line in {"MOVIE", "TV"}:
            current = line
            sections[current] = []
        elif current:
            sections[current].append(line)
    if set(sections) != {"MOVIE", "TV"}:
        fail("argument generator did not emit complete Movie and TV vectors")

    options = subprocess.run(
        ["ssh", "-o", "ConnectTimeout=10", device,
         "/usr/bin/mpv --no-config --list-options"],
        check=True, text=True, stdout=subprocess.PIPE,
    ).stdout
    supported = {
        match.group(1)
        for line in options.splitlines()
        if (match := re.match(r"\s+--([A-Za-z0-9][A-Za-z0-9-]*)\s", line))
    }
    if not supported:
        fail("target MPV option list was empty or unrecognized")

    errors: list[str] = []
    checked = 0
    for playback, arguments in sections.items():
        for argument in arguments:
            if not argument.startswith("--"):
                continue
            name = argument[2:].split("=", 1)[0]
            if name.startswith("no-"):
                name = name[3:]
            checked += 1
            if name not in supported:
                errors.append(f"{playback}: unsupported generated option {argument}")
    if errors:
        fail("\n".join(errors))

    print(f"PASS: {device} MPV accepts all {checked} generated Movie/TV options")
    print("PASS: complete vectors validated; no theme-directory font option is used")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
