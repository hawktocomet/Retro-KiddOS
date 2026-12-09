#!/usr/bin/env python3
"""Run brief, muted MPV SDL initialization checks on the connected handheld."""

from __future__ import annotations

import base64
import json
import os
from pathlib import Path
import shlex
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[3]
ARGUMENT_TEST = ROOT / "device/working-ui/tests/mpv_launch_arguments_test.cpp"

REMOTE_CHECK = r'''import json, os, signal, subprocess, sys, tempfile, time
vectors = json.loads(__import__('base64').b64decode(sys.argv[1]))
unit = 'kiddos-home.service'
if subprocess.run(['systemctl', 'is-active', '--quiet', unit]).returncode != 0:
    raise SystemExit('KiddOS Home must be active before the playback check')
if subprocess.run(['pgrep', '-x', 'mpv'], stdout=subprocess.DEVNULL).returncode == 0:
    raise SystemExit('an MPV process is already active; refusing to interrupt playback')
subprocess.run(['systemctl', 'stop', unit], check=True)
try:
    with tempfile.TemporaryDirectory(prefix='kiddos-mpv-smoke-') as temp:
        playlist = os.path.join(temp, 'tv.m3u')
        with open(playlist, 'w', encoding='utf-8') as output:
            output.write('#EXTM3U\n/storage/roms/tvshows/Pokemon Master Journeys/Season 01/S01E01.mp4\n')
        for label in ('MOVIE', 'TV'):
            args = list(vectors[label])
            if label == 'TV':
                args = [('--playlist=' + playlist) if a.startswith('--playlist=') else a for a in args]
            args = [('--watch-later-directory=' + temp) if a.startswith('--watch-later-directory=') else a for a in args]
            args = [('--input-ipc-server=' + os.path.join(temp, label.lower() + '.sock')) if a.startswith('--input-ipc-server=') else a for a in args]
            # Keep production options intact. Insert test-only overrides before
            # any media path so mute and temporary resume settings take effect
            # before playback begins.
            overrides = ['--mute=yes', '--no-save-position-on-quit',
                         '--resume-playback=no', '--msg-level=all=info']
            insertion = next((i for i, arg in enumerate(args)
                              if not arg.startswith('--')), len(args))
            args[insertion:insertion] = overrides
            environment = os.environ.copy()
            environment['ALSA_CONFIG_PATH'] = '/storage/.config/kiddos/alsa-output.conf'
            log_path = os.path.join(temp, label.lower() + '.log')
            with open(log_path, 'w+', encoding='utf-8') as log:
                process = subprocess.Popen(['/usr/bin/mpv', *args], env=environment,
                                           stdout=log, stderr=subprocess.STDOUT)
                try:
                    deadline = time.monotonic() + 12
                    data = ''
                    while time.monotonic() < deadline:
                        if process.poll() is not None:
                            log.flush(); log.seek(0); data = log.read()
                            raise RuntimeError(f'{label} MPV exited during startup ({process.returncode}):\n{data[-6000:]}')
                        log.flush(); log.seek(0); data = log.read()
                        if 'VO: [sdl]' in data and (
                            'Playing:' in data or 'Video:' in data or
                            'Video --vid=' in data
                        ):
                            break
                        time.sleep(0.2)
                    else:
                        raise RuntimeError(f'{label} MPV did not initialize SDL video and media in 12 seconds:\n{data[-6000:]}')
                    print(f'PASS: {label} initialized real MPV SDL output and media decoding')
                    for line in data.splitlines():
                        if ('VO: [sdl]' in line or 'Playing:' in line or
                            'Video --vid=' in line or line.startswith('Video:')):
                            print(line)
                    time.sleep(2)
                finally:
                    if process.poll() is None:
                        process.send_signal(signal.SIGTERM)
                        try: process.wait(timeout=5)
                        except subprocess.TimeoutExpired:
                            process.kill(); process.wait()
finally:
    subprocess.run(['systemctl', 'start', unit], check=True)
    subprocess.run(['systemctl', 'is-active', '--quiet', unit], check=True)
    print('KiddOS Home restored and active')
'''


def main() -> int:
    device = os.environ.get("KIDDOS_DEVICE", "")
    if not device:
        raise SystemExit("Set KIDDOS_DEVICE=kiddos-blue before running this check")
    compiler = os.environ.get("CXX", "g++")
    with tempfile.TemporaryDirectory(prefix="kiddos-mpv-smoke-host-") as temp:
        generator = Path(temp) / "mpv-launch-arguments"
        subprocess.run([
            compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
            str(ARGUMENT_TEST), "-o", str(generator),
        ], check=True)
        emitted = subprocess.run(
            [str(generator), "--emit-arguments"], check=True,
            capture_output=True, text=True,
        ).stdout

    vectors: dict[str, list[str]] = {}
    current = ""
    for line in emitted.splitlines():
        if line in {"MOVIE", "TV"}:
            current = line
            vectors[current] = []
        elif current:
            vectors[current].append(line)
    if set(vectors) != {"MOVIE", "TV"}:
        raise SystemExit("Argument generator did not emit both complete vectors")

    payload = base64.b64encode(json.dumps(vectors).encode()).decode()
    remote_command = "python3 -c " + shlex.quote(REMOTE_CHECK) + " " + shlex.quote(payload)
    subprocess.run([
        "ssh", "-tt", "-o", "ConnectTimeout=10",
        "-o", "PreferredAuthentications=password,keyboard-interactive,publickey",
        device, remote_command,
    ], check=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
