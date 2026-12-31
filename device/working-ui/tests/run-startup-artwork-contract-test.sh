#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 hawktocomet
set -euo pipefail

ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../../.." && pwd)"
python3 - "$ROOT" <<'PY'
from pathlib import Path
import re
import sys

root = Path(sys.argv[1])
app = (root / "device/working-ui/app/Application.cpp").read_text()
ui = (root / "device/working-ui/ui/UI.cpp").read_text()
navigation = (root / "device/working-ui/app/NavigationController.cpp").read_text()


def require(condition, message):
    if not condition:
        raise SystemExit(f"FAIL: {message}")
    print(f"PASS: {message}")


open_call = app.index("if (!openUI(ui, false, initialUI)) return 1;")
setup_end = app.index("updateSelectedGameText(ui, selected);", open_call)
startup_setup = app[open_call:setup_end]
require("refreshHomeArtwork(ui);" in startup_setup,
        "initial Home setup loads only Home artwork")
require("refreshGameArtwork(ui);" not in startup_setup and
        "refreshMediaArtwork(ui);" not in startup_setup,
        "initial Home setup defers game and media gallery artwork")

home_art = ui.split("void refreshHomeArtwork(UI& ui) {", 1)[1].split("\n}", 1)[0]
require(all(f"replace({index}," in home_art for index in range(4)),
        "Home artwork still prepares all four visible category tiles")

require(re.search(r"screen = Screen::Games;\s+refreshGameArtwork\(ui\);",
                  navigation) is not None,
        "opening Games prepares its gallery artwork")
for screen in ("Movies", "Music", "TVShows"):
    require(re.search(rf"screen = Screen::{screen};\s+refreshMediaArtwork\(ui\);",
                      navigation) is not None,
            f"opening {screen} prepares its gallery artwork")

frame = app.index("drawHome(ui, homeSelected);")
marker = app.index('logBootTiming("first-interactive-home-frame");', frame)
require(marker > frame,
        "first interactive Home frame is timestamped after presentation")
require(all(f'logUIStartupTiming(logStartupPhases, "{phase}")' in ui
            for phase in ("ui-open-start", "ui-sdl-libraries-ready",
                          "ui-renderer-ready", "ui-home-controls-ready",
                          "ui-fonts-ready",
                          "ui-text-and-theme-ready")),
        "initial SDL and asset setup phases are separately timestamped")

open_ui = ui.split("bool openUI(", 1)[1].split("bool ensureParentCenterIcons(", 1)[0]
parent_loader = ui.split("bool ensureParentCenterIcons(", 1)[1].split("\n}\n", 1)[0]
parent_icon_load = re.compile(
    r"IMG_LoadTexture\(\s*ui\.renderer,\s*paths\[index\](?:\.c_str\(\))?\s*\)"
)
require(not parent_icon_load.search(open_ui) and
        parent_icon_load.search(parent_loader),
        "Parent Center icons are loaded on demand after Home startup")
require('logUIStartupTiming(true, "ui-parent-icons-ready")' in parent_loader and
        app.index("ensureParentCenterIcons(ui)") < app.index("drawParentCenter(ui"),
        "Parent Center icons are ready before its first rendered frame")
PY
