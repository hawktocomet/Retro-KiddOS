#!/usr/bin/env python3
"""Host MPV regression for watch-later resume on a 60-second synthetic movie."""

from __future__ import annotations

import json
import os
from pathlib import Path
import shutil
import socket
import subprocess
import tempfile
import time


ROOT = Path(__file__).resolve().parents[3]


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def request(socket_path: Path, command: list[object]) -> dict[str, object]:
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as connection:
        connection.settimeout(1)
        connection.connect(str(socket_path))
        connection.sendall((json.dumps({"command": command}) + "\n").encode())
        data = bytearray()
        while b"\n" not in data and len(data) < 8192:
            chunk = connection.recv(4096)
            if not chunk:
                break
            data.extend(chunk)
    return json.loads(bytes(data).splitlines()[0])


def wait_socket(process: subprocess.Popen, socket_path: Path) -> None:
    deadline = time.monotonic() + 8
    while time.monotonic() < deadline:
        if socket_path.exists():
            return
        if process.poll() is not None:
            raise AssertionError(f"mpv exited before IPC became ready: {process.returncode}")
        time.sleep(0.02)
    raise AssertionError("mpv IPC socket did not become ready")


def stop(process: subprocess.Popen, socket_path: Path) -> None:
    if process.poll() is None:
        request(socket_path, ["quit"])
        process.wait(timeout=8)
    require(process.returncode == 0, f"mpv exited with status {process.returncode}")


def main() -> int:
    mpv = shutil.which("mpv")
    ffmpeg = shutil.which("ffmpeg")
    if not mpv or not ffmpeg:
        print("SKIP: host mpv and ffmpeg are required for the 60-second resume integration")
        return 0

    ROOT.joinpath("build").mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="kiddos-movie-resume-", dir=ROOT / "build") as temporary:
        root = Path(temporary)
        video = root / "synthetic-60-second-movie.mp4"
        subprocess.run([
            ffmpeg, "-hide_banner", "-loglevel", "error", "-y",
            "-f", "lavfi", "-i", "color=c=blue:s=160x90:r=10",
            "-t", "60", "-an", "-c:v", "mpeg4", "-q:v", "15", str(video),
        ], check=True, timeout=30)

        watch_later = root / "movie-watch-later"
        # Mirrors MovieLauncher: the product creates this directory before exec.
        watch_later.mkdir(parents=True)
        first_socket = root / "first.sock"
        args = [
            mpv, "--no-config", "--no-terminal", "--vo=null", "--ao=null",
            "--msg-level=all=error", "--save-position-on-quit=yes",
            "--resume-playback=yes", f"--watch-later-directory={watch_later}",
            "--speed=16", "--start=20", f"--input-ipc-server={first_socket}",
            str(video),
        ]
        first = subprocess.Popen(args, stdout=subprocess.DEVNULL,
                                 stderr=subprocess.DEVNULL)
        try:
            wait_socket(first, first_socket)
            deadline = time.monotonic() + 8
            saved_from = 0.0
            while time.monotonic() < deadline:
                response = request(first_socket, ["get_property", "playback-time"])
                if isinstance(response.get("data"), (int, float)):
                    saved_from = float(response["data"])
                    if saved_from >= 20.5:
                        break
                time.sleep(0.05)
            require(saved_from >= 20.5, f"first playback did not reach test point: {saved_from}")
            stop(first, first_socket)
        finally:
            if first.poll() is None:
                first.kill()
                first.wait(timeout=5)

        require(any(watch_later.iterdir()), "mpv did not write a watch-later checkpoint")

        second_socket = root / "second.sock"
        second_args = [
            mpv, "--no-config", "--no-terminal", "--vo=null", "--ao=null",
            "--msg-level=all=error", "--save-position-on-quit=yes",
            "--resume-playback=yes", "--pause=yes",
            f"--watch-later-directory={watch_later}",
            f"--input-ipc-server={second_socket}", str(video),
        ]
        second = subprocess.Popen(second_args, stdout=subprocess.DEVNULL,
                                  stderr=subprocess.DEVNULL)
        try:
            wait_socket(second, second_socket)
            deadline = time.monotonic() + 8
            resumed = None
            while time.monotonic() < deadline:
                response = request(second_socket, ["get_property", "playback-time"])
                value = response.get("data")
                if isinstance(value, (int, float)) and float(value) > 1:
                    resumed = float(value)
                    break
                time.sleep(0.05)
            require(resumed is not None and abs(resumed - saved_from) < 2.0,
                    f"60-second clip did not resume near {saved_from}s: {resumed}")
            stop(second, second_socket)
        finally:
            if second.poll() is None:
                second.kill()
                second.wait(timeout=5)

    print("PASS: MPV saved and resumed a 60-second synthetic movie away from EOF")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
