# Game Launch Regression Investigation — 2026-12-09

## Finding

The owner-reported immediate return from a selected game is real, but its
runtime cause is not established from the available offline evidence. I found
no source change to the accepted native game launcher or game catalog between
the previously working Christmas release and recovery commit `76ecaa4`. The
recovery candidate includes the expected emulator runtime and logs game
selection, launch failures, and RetroArch exit status to the system journal.
No handheld was accessed or modified during this investigation.

## Launch path inspected

1. KiddOS loads the sixteen on-device slot references from
   `/storage/.config/kiddos/slots.conf`. Media Manager publishes entertainment
   files, while KiddOS Parent Center owns visibility and slot assignment.
2. `GameCatalog::loadGameSlots()` resolves assigned references against
   `/storage/roms`, checks the selected platform and installed core, and
   publishes launchable games to the UI.
3. `GameLauncher::launchGame()` checks the ROM, RetroArch executable, core,
   configuration, and platform profile, prepares its per-game profile, forks
   `/usr/bin/retroarch`, waits for its process, records its exit, and returns to
   the library.
4. The selected core is resolved under `/storage/cores` or
   `/usr/lib/libretro`. The base RetroArch configuration and KiddOS profile
   paths are checked by the launcher before it starts RetroArch.

The factory `kiddos-home.service` requires runtime integrity and hardware
initialization, waits for local storage and the emulator overlay mounts, and
requires `/storage/roms`. The `kiddos.target` wants the overlay mounts. The
candidate SYSTEM includes RetroArch, all seven core binaries and their
Libretro `.info` files. STORAGE includes the Gambatte core, launch profiles,
and default config. The candidate image validation independently confirmed
the SYSTEM and STORAGE contents read back from the assembled image.

The launch source files are unchanged from `release/christmas-2026`:

- `device/working-ui/services/GameLauncher.cpp`
- `device/working-ui/services/GameCatalog.cpp`
- `device/working-ui/services/GamePlatform.hpp`

The packaged KiddOS UI hash is the frozen accepted hash
`4115713ab5a4c1615a522e76aee88b3f97da59bf6caea37fd99a40f664970cc1`.

## Verification

The following existing host suites passed on the recovery branch:

- `run-game-launch-profile-tests.sh`
- `run-game-progress-store-tests.sh`
- `run-game-assistance-store-tests.sh`
- `run-catalog-refresh-controller-tests.sh`
- `run-media-playback-gamepad-tests.sh`
- `retroarch-input-regression-test.sh`

These validate game-profile construction, save-progress behavior, catalog
refresh, input mappings, and launch-related support logic. They do not run the
ARM64 emulator on the handheld display or establish physical game acceptance.

## Remaining uncertainty

No retained launch-attempt log identifies which handheld, game, platform, ROM
path, RetroArch exit status, or failed system unit accompanied the owner's
observation. A missing or unreadable game path, a per-device mount failure, a
core/content mismatch, or a runtime-only RetroArch error therefore cannot be
distinguished yet. Do not enable unrelated services or change the accepted
kernel, DTB, or emulator configuration without that evidence.

The recovery image's early and periodic offline snapshots include failed units,
jobs, relevant service states, a bounded journal tail, and credential-filtered
KiddOS/RetroArch output. `GameLauncher` reports failed path/core/config checks
and RetroArch exit status through the same journal. The periodic diagnostic
timer runs for a bounded 35-minute window and keeps changed snapshots on the SD
card for offline retrieval. If wireless SSH is restored, the existing optional
game-progress trace at
`/storage/.config/kiddos/diagnostics/game-progress` adds the full RetroArch
arguments and decoded exit status; it is not enabled by default.

The physical acceptance failure remains open. Keep the failing SD card intact.
When testing is authorized, use a separate candidate card first, capture the
offline logs using the procedure in
`tools/release-image/OFFLINE-WIFI-RECOVERY.md`, and test a known-supported GB or
GBC game before expanding to other platforms. Report game and platform names
from the logs, but do not include network credentials or saved profiles.
