#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"

python3 - "$PROJECT_ROOT" <<'PY'
from pathlib import Path
import sys

root = Path(sys.argv[1])
ui = (root / "ui/UI.cpp").read_text(encoding="utf-8")
app = (root / "app/Application.cpp").read_text(encoding="utf-8")
main = (root / "main.cpp").read_text(encoding="utf-8")
markers = (
    "ui-theme-settings-ready",
    "ui-sdl-init-start",
    "ui-sdl-init-ready",
    "ui-joystick-init-start",
    "ui-joystick-init-ready",
    "ui-img-png-init-start",
    "ui-img-png-init-finish",
    "ui-img-jpeg-init-start",
    "ui-img-jpeg-init-finish",
    "ui-ttf-init-start",
    "ui-ttf-init-finish",
    "ui-sdl-libraries-ready",
    "ui-joystick-probe-start",
    "ui-joystick-probe-finish",
    "ui-window-create-start",
    "ui-window-ready",
    "ui-renderer-create-start",
    "ui-renderer-ready",
)
positions = [ui.index(f'"{marker}"') for marker in markers]
if positions != sorted(positions):
    raise SystemExit("SDL startup profiling markers are out of order")
if "SDL_Init(SDL_INIT_VIDEO)" not in ui or \
        "SDL_InitSubSystem(SDL_INIT_JOYSTICK)" not in ui:
    raise SystemExit("SDL startup must initialize video and joystick separately")
if "SDL_INIT_AUDIO" in ui:
    raise SystemExit("Home must not initialize SDL audio")
if "SDL_GetCurrentVideoDriver()" not in ui:
    raise SystemExit("SDL profiling does not record the selected video backend")
for phase in ("home-first-input-poll-start", "home-first-input-poll-ready",
              "home-first-playback-update-start", "home-first-playback-update-ready",
              "home-first-catalog-refresh-start", "home-first-catalog-refresh-ready",
              "home-first-status-poll-start", "home-first-status-poll-ready",
              "home-first-state-publish-ready"):
    if f'logBootTiming("{phase}")' not in app:
        raise SystemExit(f"missing first-loop phase marker: {phase}")
if app.index('logBootTiming("home-initial-battery-read-start")') > \
        app.index('logBootTiming("ui-initialization-start")'):
    raise SystemExit("initial battery read does not overlap UI initialization")
if app.index('initialBatteryRead.get()') < \
        app.index('logBootTiming("ui-initialization-complete")'):
    raise SystemExit("initial battery reading is joined before UI setup completes")
app_markers = (
    "catalog-scan-joined",
    "home-artwork-start",
    "home-artwork-complete",
    "home-content-ready",
    "home-first-loop-ready",
    "home-first-draw-start",
    "home-first-draw-finish",
    "first-interactive-home-frame",
)
app_positions = [app.index(f'"{marker}"') for marker in app_markers]
if app_positions != sorted(app_positions):
    raise SystemExit("catalog/artwork/first-Home profiling markers are out of order")
if "main-entry" not in main or "application-object-ready" not in main:
    raise SystemExit("process startup markers are incomplete")
print("PASS: SDL video and joystick phases, backend, and first-loop timings are recorded")
PY
