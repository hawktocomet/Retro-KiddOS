# KiddOS Factory Stabilization — 2026-12-09

This handoff supersedes the pre-acceptance status in
[`2026-12-09-morning-handoff.md`](2026-12-09-morning-handoff.md). Owner
observations below are kept separate from host validation of the corrected
candidate.

## Executive summary

The owner physically accepted the earlier Wi-Fi recovery candidate on the
disposable card: direct KiddOS boot, Wi-Fi/SSH, reconnect after reboot, manual
content installation, game launch and save/resume, and movie, music, and TV
playback were reported working. That is acceptance of the earlier candidate
only.

The game-launch failure is now explained: the writable RetroArch configuration
was missing `savestate_directory`. The launcher had reported an unrelated ROM
root failure. The factory builder now provisions and validates a save-state
directory inside the documented KiddOS game-progress area. Movie playback
already requested MPV resume; movie startup now also creates and validates its
watch-later directory. The journal boot failure remains unresolved at root
cause because device logs could not be read.

A corrected candidate image, compressed image, and empty GAMES partition
template are available and pass host validation. **The corrected candidate has
not been written to an SD card or physically accepted.** No handheld or card
was modified during this work. Host free space is 24 GiB, above the 15 GiB
minimum.

## Findings and changes

### Games and progress

- Confirmed cause from the owner’s manual recovery: RetroArch lacked
  `savestate_directory` in `/storage/.config/retroarch/retroarch.cfg`; creating
  the directory and adding that setting restored launch and progress.
- The factory now sets
  `/storage/.config/kiddos/game-progress/states`, creates the directory, and
  validates that setting and `sort_savestates_enable` both in the writable
  STORAGE defaults and in the assembled ext4 read-back.
- `GameProgressStore` now distinguishes an unverified ROM path, missing core,
  missing/invalid save-state directory, and missing core information. The
  launcher reports the actual issue instead of always blaming the ROM root.
- Existing progress fingerprints, preservation behavior, Reset Resume Point
  safeguards, and native save routing remain in place. The chosen location is
  documented in [`GAME_LIBRARY.md`](../GAME_LIBRARY.md) and the SD-card data
  contract.

### Persistent journal

- Root cause is **not confirmed**. Owner reported a boot-time status 1 and a
  successful manual restart. The UUID symlink race remains a hypothesis.
- The service now orders after `var.mount`, `local-fs.target`, and
  `storage.mount` without requiring STORAGE, so the best-effort service does
  not pull in a mount or gate KiddOS Home. Its failure messages distinguish an
  absent mount, wrong filesystem, UUID mismatch, and filesystem error.
- Read-only SSH inspection was attempted through `PRIVATE_DEVICE_ALIAS` and denied by
  host authentication. No device credentials were read or changed, and no
  device logs were available to establish the boot failure’s cause.

### Movies

- The documented product behavior already intends movie resume. The launcher
  already supplied MPV’s `--save-position-on-quit=yes`,
  `--resume-playback=yes`, and a dedicated watch-later path.
- Movie startup now creates and checks that directory before starting MPV,
  matching the TV launcher’s preparation behavior. Failure is reported
  explicitly. This is a targeted candidate correction; physical root cause
  and physical movie resume after the change remain unverified.
- The host MPV 0.41 integration test saved and resumed a synthetic 60-second
  clip at 20 seconds. An additional host run resumed from 20, 50, 55, and 58
  seconds. These runs do not establish behavior of the handheld’s packaged
  MPV or physical acceptance. TV’s current saved resume is the selected
  episode index, so it is not identical to movie timestamp resume.

## Candidate artifacts

Directory:

`build/factory-release/20261209-final-stabilization-aa217b0/`

| Artifact | Bytes | SHA-256 |
| --- | ---: | --- |
| `kiddos-owned-boot-2026-12-07.img` | 7,948,206,080 | `c29d182b045911c415d630915fac69e2317298b376eb00eecbb9e299027a668d` |
| `kiddos-owned-boot-2026-12-07.img.gz` | 2,188,502,983 | `7a89db87033d1fc852c1cef49ee1a8a2e02a8672190bc8164f3771ea08c63c4d` |
| `GAMES.template.exfat` | 4,710,203,392 | `29dc226802c8805b39d46eaa1c37e06cd91fc40ae84aa29ce018bfe2b4a2504f` |

[`SHA256SUMS`](../../build/factory-release/20261209-final-stabilization-aa217b0/SHA256SUMS)
passes for all three files. The compressed stream was fully decompressed and
its digest matched the raw image. The GAMES template digest matches partition
3; its entertainment category directories are empty. The manifest records the
payload source commit (`aa217b0`) and final validation commit (`7b9d9d4`), and
states `device_bootability=not-tested` and `physical_acceptance=pending-owner`.

The initial builder run stopped before packaging because a stale static
predicate expected `--mountpoint` while the shipped diagnostics use the
shared `describe_mount()` helper. That validator was corrected, the assembled
raw image and saved SYSTEM/STORAGE read-backs were revalidated, and packaging
resumed without repeating filesystem assembly. The recovered scratch is
retained and marked `recovered`. Build-log provenance buffering was corrected
as well.

Earlier recovery candidate, retained unchanged:

`build/factory-release/20261208-wifi-ssh-stabilization-76ecaa4/kiddos-owned-boot-2026-12-07.img`

SHA-256: `f0ee2ca8959c5938d9f59a6404e07f6b6e741141f6fb2d326c850e411a479e54`.
It matches its saved checksum. Owner’s raw card read-back and physical
acceptance apply to that earlier candidate, not the corrected candidate above.

## Automated verification

Passed focused tests and build checks:

- `bash device/working-ui/tests/run-game-progress-store-tests.sh`
- `bash device/working-ui/tests/run-game-launch-profile-tests.sh`
- `bash device/working-ui/tests/run-movie-watch-later-directory-tests.sh`
- `bash device/working-ui/tests/run-mpv-output-config-regression-test.sh`
- `python3 tools/release-image/tests/factory-provisioning-test.py`
- `python3 tools/release-image/tests/factory-boot-diagnostics-test.py`
- `python3 tools/release-image/tests/journal-storage-startup-test.py`
- `python3 tools/release-image/tests/build_safety_test.py` — 7 tests passed
- ARM64 KiddOS UI cross-compile with `-Wall -Wextra -Werror`; output hash
  `e88c5b7ea09c1e0d5510163e3fc68738ec13aaaefa010ec133bdc7dc4cacddd5`
- Factory input hashes, source-tree pin, host tools, and image geometry
  preflight.
- Final image partition geometry, boot FAT, kernel/DTB/boot configuration,
  ext4, exFAT, SquashFS, systemd dependencies, runtime inventory, STORAGE
  RetroArch configuration, save-state directories, content-free GAMES
  template, and compressed-image round trip.
- `sha256sum -c SHA256SUMS` — all three artifacts `OK`.

No tests were skipped in these focused runs. The complete repository test suite
was not run. Automated host checks and the earlier owner acceptance do not
establish physical acceptance of the corrected candidate.

## Storage and preservation

- `build/overnight-image-scratch` was absent after restart; there was no data
  at that named path to reuse or remove.
- The build’s existing `keep=3` failed-run retention removed the oldest
  generated scratch marked failed when the new failed run was recorded. No
  release image, stock input, original Christmas release, or physical card was
  targeted. The current recovered build scratch and the separate Wi-Fi
  recovery-candidate scratch remain preserved.
- Current free space: 24 GiB. The original stock image, known-working
  Christmas release, earlier recovery candidate, and failing physical card
  remain unchanged. Media Manager and entertainment source files were not
  modified.

## Commits and push

Branch: `stabilization/wifi-ssh-recovery-2026-12-08`

All commits below were pushed to `origin`:

- `aa217b00f9e3498531e5f7a20d4d39819285240a` — game-progress, movie resume
  preparation, journal ordering/diagnostics, factory defaults and GAMES
  template.
- `594fb48` — align assembled mount-diagnostic validation with the shipped
  mount helper.
- `e2b5537` — preserve recovered build scratch evidence.
- `7b9d9d4` — flush build provenance into the release log.

The pre-existing untracked `--help/` path remains untouched.

## Owner verification steps

1. Verify the release artifacts on the workstation:

   ```sh
   cd ~/Projects/Retro-Pixel-Pocket/KiddOS-Factory/build/factory-release/20261209-final-stabilization-aa217b0
   sha256sum -c SHA256SUMS
   ```

2. When ready to provision, use **only the disposable 8 GB test card**. Keep
   the previously working card and failing original card unchanged. Identify
   the target after inserting the disposable card with `lsblk` and use its
   stable whole-card `/dev/disk/by-id/...` path. The image is exactly
   7,948,206,080 bytes. After independently confirming that device path, write
   the raw `.img` and flush it:

   ```sh
   sudo dd if=kiddos-owned-boot-2026-12-07.img \
     of=/dev/disk/by-id/REPLACE_WITH_DISPOSABLE_CARD bs=4M conv=fsync status=progress
   sync
   ```

   Verify the whole image read-back before booting:

   ```sh
   sudo cmp -n 7948206080 kiddos-owned-boot-2026-12-07.img \
     /dev/disk/by-id/REPLACE_WITH_DISPOSABLE_CARD
   ```

3. Boot that disposable card on Blue and freely evaluate direct boot to Home,
   KiddOS Wi-Fi connection, SSH, clean-reboot Wi-Fi reconnection, a supported
   Gambatte game with automatic save and resume, controller exit, movie
   mid-play exit and resume, music playlist playback, and TV episode playback
   and resume. For the short movie sample, leave it mid-play rather than at
   completion so the test checks resume away from the end of the file.

4. If SSH is available, collect only non-secret status and journal evidence:

   ```sh
   KIDDOS_DEVICE=PRIVATE_DEVICE_ALIAS
   ssh "$KIDDOS_DEVICE" 'systemctl is-active connman.service sshd.service kiddos-home.service kiddos-journal-storage.service; systemctl --failed --no-pager; journalctl -b -u kiddos-journal-storage.service --no-pager; grep -F "savestate_directory = \"/storage/.config/kiddos/game-progress/states\"" /storage/.config/retroarch/retroarch.cfg; test -d /storage/.config/kiddos/game-progress/states'
   ```

5. If Wi-Fi/SSH is unavailable, safely shut down and remove only the
   disposable card. Retrieve its bounded diagnostics offline with the
   read-only helper from an Arch workstation:

   ```sh
   sudo ~/Projects/Retro-Pixel-Pocket/KiddOS-Factory/tools/release-image/retrieve-boot-diagnostics.sh \
     /dev/disk/by-id/REPLACE_WITH_DISPOSABLE_CARD \
     "$HOME/kiddos-owner-evidence-2026-12-09"
   ```

Report corrected-candidate physical acceptance only after these checks are
performed on that candidate. Until then it remains a host-validated,
physically unaccepted release candidate.

## Final handheld stabilization addendum — December 9, 2026

This addendum records the follow-up stabilization work after the original
handoff above. It supersedes its earlier Blue SSH-denied and 24 GiB free-space
notes for the current working state. The original Christmas release worktree
remains clean and unchanged. The current branch remains
`stabilization/wifi-ssh-recovery-2026-12-08`; the pre-existing untracked
`--help/` user artifact was not touched.

Source commits in this handoff:

- `75f066f7fd44d019b8f4845af1f60838b8f94778` — shared video overlay,
  presentation cycling, previews and targeted Blue UI deployment.
- `e4b5a84b83a4c6ca1052695df2151bc09f494ece` — effective RetroArch defaults,
  journal mounted-device identity validation and card-provisioner outcomes.
- Development provisioning and this final report are committed separately.

### Handheld gaming presentation

- The factory now sets `video_font_enable = "false"` and
  `video_shader_enable = "true"`, while preserving the approved
  `handheld-lcd.glslp` preset and nearest-filtered `lcd1x.glsl` shader.
- It provisions Gambatte's global core option and the more-specific
  `config/Gambatte/Gambatte.opt` override as
  `gambatte_gb_colorization = "GBC"`, preserving other core options. It
  validates both effective STORAGE values, the absence of GB/GBC platform
  profile overrides, and GameLauncher configuration arguments. This preserves
  native GBC colors while applying compatibility color to original GB titles.
- Blue's effective state was inspected before deployment: the base config
  disables RetroArch text and enables shaders; its active Gambatte per-core
  override is `GBC`, although the unused global Gambatte option remains
  disabled. No device configuration was modified during the targeted UI
  deployment. Owner physical checks of GB/GBC colors, LCD grid and notification
  absence remain pending for this source update.

### Shared movie and TV video overlay

- Movies and TV now use `MpvVideoOverlay`, rendered through MPV IPC over the
  already-running MPV SDL video output. It displays title, artwork, episode
  information, progress/time, pause state, Fit/Stretch/Crop mode and existing
  controller hints. It uses the music player's Cabin typography, blue accent
  and translucent lower panel.
- Video presentation starts at Fit and Y cycles Fit → Stretch → Crop → Fit.
  Each mode explicitly sets both `video-aspect-override` and `panscan`. The
  transition only adds/removes MPV OSD overlays; it does not alter the video
  viewport. The TV forced-square startup option and MPV's generic seek bar are
  removed. Existing audio guard, resume flags, episode tracking, hardware
  notices and controller actions remain in the launchers.
- The overlay uses a three-second idle timeout and 250 ms opacity transition.
  Pause and held seeking keep it visible; release restarts the timeout. Artwork
  updates use short-lived, mode-0600 bitmap files retained until MPV
  acknowledges each IPC command, then removed. One multiline ASS overlay
  replaces repeated per-element IPC updates. MPV's documentation recommends
  multiline ASS data over multiple overlays for this use
  ([MPV IPC overlay commands](https://github.com/mpv-player/mpv/blob/v0.35.0/DOCS/man/input.rst)).
- On Blue, the packaged MPV is 0.35.0-UNKNOWN, SHA-256
  `eeb13262068bed5552abbfcf0279e3c3ed19c16e654966701b53b10c9dc6713a`. Its
  compiled output list includes SDL. A headless instance of that exact binary
  accepted and returned Fit, Stretch and Crop property values and accepted
  multiline `osd-overlay` update/removal commands. The probe used `vo=null`
  and no audio, so it did not compete with KiddOS SDL or disturb Home. Actual
  handheld playback appearance and Y-button behavior remain owner acceptance
  items.
- Actual renderer previews were regenerated at 720×720 from
  `renderVideoOverlayAss()` and the existing Totoro and Pokémon sample artwork.
  They are at
  `~/Projects/Retro-Pixel-Pocket/Build-Workspace/build/video-overlay-previews/movie.png`
  and `~/Projects/Retro-Pixel-Pocket/Build-Workspace/build/video-overlay-previews/tv.png`.
  The preview package and copyrighted source media are outside Git.

### Journal storage and compact-card provisioner

- Blue's current boot journal shows the original persistent-journal UUID
  resolution failure at 17:17 and a successful manual start at 17:22. Current
  mountinfo reports `/storage` as ext4 from `/dev/mmcblk0p2`, major:minor
  `179:2`; the service is active with no failed systemd units. The early
  failure's root cause is still unconfirmed.
- The factory helper now checks mountinfo's major:minor against the actual
  mounted block node, then verifies ext4 magic and UUID from that device's
  superblock. This retains strict STORAGE identity validation without relying
  on early `/dev/disk/by-uuid` link timing. Journal startup remains best effort
  and does not become a Home dependency. The focused test covers matching and
  mismatching device identity and superblock UUID.
- The Linux provisioner keeps whole-device identity, layout and unmount checks,
  flushes writes, and performs complete readback verification. It distinguishes
  write and verification failures, verified USB safe removal, and verified
  native MMC removal requiring owner action. USB still requires successful
  power-off. The native MMC exception is limited to the reader that rejects
  `udisksctl power-off`. The test suite covers these result states; no card was
  written or physically provisioned in this phase.

### Christmas release parity audit

The original `release/christmas-2026` worktree was clean before and after this
read-only comparison. Of 196 files under `device/working-ui` in the Christmas
worktree, 183 are byte-identical; the 13 changes and 10 additions are confined
to game progress/diagnostics, movie resume preparation, shared video overlay,
presentation input, and tests/deployment helpers. No Christmas UI files were
missing from the current tree.

| Area | Audit result |
| --- | --- |
| Home and Parent Center | Source and screens unchanged. |
| Game launch, save and resume | Existing ROM/core/profile behavior is retained; the progress store now resolves validated state paths and better reports missing prerequisites. Focused launch/progress suites pass. |
| Movie playback and resume | SDL VO, `kiddos_guard`, watch-later flags and controller actions remain. Startup now prepares the resume directory; host synthetic resume test passes. |
| TV playback and episode progress | Playlist/episode progress flow and controller actions remain; the old forced-square option is removed. |
| Music and playlists | Music UI, catalog, controls and playback source are byte-identical to the Christmas worktree; all current music-related frontend runners pass. |
| Controller, volume and brightness | Existing shared hardware/control implementation is unchanged. The only new input is the requested video-only BTN_NORTH press cycle. |
| Wi-Fi, SSH and startup | Factory startup intentionally uses the KiddOS target/services and recovery/health policy introduced by the migration. Wi-Fi defaults off, SSH host keys are generated on-device, and no credentials are embedded. Current Blue core services and storage passed passive health checks; reboot/reconnect remains untested. |
| Runtime assets/dependencies | The video overlay uses already-linked SDL_image and Cabin. The factory runtime inventory and build tests cover the required KiddOS assets and libraries; no new package dependency was introduced. |
| Multiplayer | Deliberately excluded; no multiplayer functionality was restored. |

No unintended source regression was identified in the audited areas. This is a
source/configuration parity result, not a full-release or physical acceptance
claim.

### Private development provisioning package

The optional package is at
`~/Projects/Retro-Pixel-Pocket/Build-Workspace/build/development-provisioning-20261209-runtime-pinned/`.
It has separate `development-GAMES/` and `development-STORAGE/` trees, nine
existing private sample files, and seed files assigning Games, Movies, Music
and TV Shows to their four featured Home slots. It contains no OS image. Its
manifest pins the exact content-free release image digest
`c29d182b045911c415d630915fac69e2317298b376eb00eecbb9e299027a668d` and GAMES
template digest `29dc226802c8805b39d46eaa1c37e06cd91fc40ae84aa29ce018bfe2b4a2504f`.
It also pins the release runtime inventory digest
`30e2af0e0630a240f65638d890796d6f347f43ada7e35a162ea0f192991bda2b` and
validates that the eight required GAMES runtime paths are present in that
inventory. The README instructs developers to provision the exact pinned
release image first, then overlay the separate development GAMES and STORAGE
seed trees. Manifest flags confirm `os_payload_included=false`,
`private_media_in_release=false` and `credentials_included=false`. Tests verify
the release image remains unchanged and reject missing runtime entries. All
nine sample files and two seeds pass package checksum validation. The package,
ROM and media are untracked external artifacts and must remain private. The
tooling was validated without building another OS image.

### Focused validation and device deployment

- All 31 `device/working-ui/tests/run-*.sh` frontend runners passed.
- Release configuration, RetroArch input, journal startup, factory diagnostics,
  factory audit, safe-removal outcomes, development package, Wi-Fi recovery
  and 7 build-safety tests passed. `git diff --check` and changed shell syntax
  checks passed.
- The UI cross-compiled for ARM64 with `-Wall -Wextra -Werror`; final binary
  SHA-256 is `940408aaaaafd8a168494ac5bf0e6bf79349b8b25e3871fa12aa76f43c2b7d04`
  (933,704 bytes). No full factory image or candidate-v4 was built.
- The initial SFTP transfer attempt created only a zero-byte staging file and
  did not change the installed executable; that temporary file was removed.
  The deployment helper was changed to stream the executable through the
  authenticated SSH session. Deployment completed on Blue at 14:27, verified
  the installed SHA-256 above, restarted only `kiddos-home.service`, and passed
  service and storage mount health checks. Blue remains at normal Home.
- The exact pre-deployment executable remains at
  `/storage/roms/.kiddos/kiddos-ui.pre-stabilization-20261209-142706-36349`.
  Its original SHA-256 is
  `e88c5b7ea09c1e0d5510163e3fc68738ec13aaaefa010ec133bdc7dc4cacddd5`.
  To restore it if the owner reports a regression:

  ```sh
  KIDDOS_DEVICE=PRIVATE_DEVICE_ALIAS
  ssh "$KIDDOS_DEVICE" 'set -eu; systemctl stop kiddos-home.service; cp -p /storage/roms/.kiddos/kiddos-ui.pre-stabilization-20261209-142706-36349 /storage/roms/.kiddos/kiddos-ui; sync; systemctl start kiddos-home.service; sleep 3; systemctl is-active kiddos-home.service; sha256sum /storage/roms/.kiddos/kiddos-ui'
  ```

  Confirm the restored hash matches the original value before concluding
  rollback. No device configuration files were changed.
- Deployment scope is only
  `/storage/roms/.kiddos/kiddos-ui`; there is no device configuration change.
  SSH, Home, hardware, ConnMan, storage mounts and free space are checked before
  and after. The existing executable is retained at the reported rollback
  path. No reboot, playback, physical SD operation, original-card access or
  Purple/Green access occurred.
- A separate read-only post-deployment check confirmed all five services
  (`kiddos-home`, `kiddos-hardware`, ConnMan, SSH and journal storage) active,
  zero failed units, both filesystems mounted, installed and backup hashes
  matching the expected values, and 4.3 GiB free on GAMES.
- A later deploy preflight briefly returned `No route to host` before issuing
  any device command. After reachability returned, a read-only SSH check
  reconfirmed the installed UI SHA-256 above, all five services active, zero
  failed units, and both storage mounts healthy. No device file was changed by
  the failed preflight; the deployed binary already matches the final source.
- Host free space at final validation was 41 GiB, above the 15 GiB floor.
  Original release candidates and build artifacts were preserved.

### Physical acceptance gate

After deployment health and checksum verification, leave Blue at normal Home.
The owner can evaluate the new build freely and return consolidated results:

- GB compatibility color, native GBC colors, LCD grid and no RetroArch text
  notifications.
- Game save/resume and the existing assistance, controls and exit behavior.
- Music playback/playlist behavior and existing video volume/brightness.
- Reboot and wireless reconnection, if included in the owner's acceptance
  session.

The owner has since physically passed movie and TV launch, overlay hiding during
playback, pause visibility, seeking and progress feedback, held seeking, Y-button
Fit → Stretch → Crop cycling, movie timestamp resume and TV progress. These
checks remain accepted after this visual-only change and do not need to be
repeated without a new behavior defect. The visual refinement itself remains
pending owner review. Do not generate candidate-v4 or reflash a card before the
owner approves physical testing.

## Follow-up: MPV command-line regression correction — December 9, 2026

Owner physical testing found that both Movies and TV returned Home because
packaged MPV 0.35.0-UNKNOWN does not implement `--sub-fonts-dir`. Its exact
installed binary SHA-256 is
`eeb13262068bed5552abbfcf0279e3c3ed19c16e654966701b53b10c9dc6713a`. The
unsupported argument was removed. `--osd-font=Cabin` and the overlay's Cabin
ASS face remain; playback no longer references EmulationStation theme paths.

Movie and TV now use complete argument vectors from
`device/working-ui/services/MpvLaunchArguments.hpp`. The host test asserts both
full vectors and rejects theme-directory font options. The target compatibility
check compared all 42 generated option names against Blue's actual MPV option
table. On Blue, the actual movie and TV sample paths then initialized MPV's SDL
video output and H.264 decoding (`VO: [sdl] 640x360 yuv420p`) using those
production-generated vectors. The bounded checks were muted, used temporary
resume paths, stopped the test players and restored KiddOS Home; no resume,
episode progress or content configuration was changed.

The corrected ARM64 executable is 934,056 bytes, SHA-256
`66f27f6af21b25ee73941e1bdbc1a1fe0880c1cd1053e2b345a27618dfb1d7e0`. It was
deployed with the targeted UI procedure. Final passive SSH verification showed
that hash installed, all five core services active, no failed units, both
storage mounts healthy and no MPV process left running.
The source and target regression checks are committed and pushed as
`5263f3d90d7fdd6074ac31ccf18352ab8903d83c` on
`stabilization/wifi-ssh-recovery-2026-12-08`.

The executable present before this fix is retained at
`/storage/roms/.kiddos/kiddos-ui.pre-stabilization-20261209-151838-42538`
(SHA-256 `940408aaaaafd8a168494ac5bf0e6bf79349b8b25e3871fa12aa76f43c2b7d04`).
The original known-working rollback remains at
`/storage/roms/.kiddos/kiddos-ui.pre-stabilization-20261209-142706-36349`
(SHA-256 `e88c5b7ea09c1e0d5510163e3fc68738ec13aaaefa010ec133bdc7dc4cacddd5`).
Use the same rollback command above with the desired backup path. Physical
overlay interaction and presentation cycling remain owner acceptance checks.

## Follow-up: video overlay visual refinement — December 9, 2026

The owner reported nine physical passes on the deployed movie/TV experience:
both launch paths, overlay hiding during playback, persistent pause controls,
seeking/progress feedback, held seeking, Y-button presentation cycling, movie
timestamp resume and TV progress. Overlay appearance and typography were the
single failing category. This iteration addresses that visual feedback only;
the previously passed playback behavior should not be repeated absent a new
regression.

The shared renderer resolves the active theme using the existing
`ThemeSettingsStore` and `ThemePalette`, and now converts theme RGB values to
ASS BGR correctly. The lower overlay, presentation chip, progress track, text
and controller badges use the selected palette. A deployed Tabler movement
icon identifies the current view mode; title hierarchy, aligned hint badges,
rounded poster/backplate and missing-art fallback follow the existing Cabin and
music-player styling. The progress bar uses the music player's rounded track,
accent fill and light end marker. The video remains an MPV OSD layer; overlay
transitions do not resize or reposition it. Playback handling and MPV command
line arguments are unchanged.

Sixteen 720×720 movie/TV previews cover all eight KiddOS themes. They use the
actual `renderVideoOverlayAss()` generator, existing private sample footage,
artwork and the current Tabler icon. The previews and renderer are outside the
repository at
`~/Projects/Retro-Pixel-Pocket/Build-Workspace/build/video-overlay-previews/`.
The host free-space check remains 41 GiB.

Focused controller/overlay, overlay pause, generated MPV arguments, MPV output
configuration, movie watch-later/resume, music playback controller, music
transport layout, music workflow, theme settings/palettes and architecture tests
passed. The preview script rendered 16 frames and checked each at 720×720. Blue's
MPV 0.35.0-UNKNOWN accepted all 42 generated Movie/TV command-line options; no
new MPV option was introduced. ARM64 compilation passed with `-Wall -Wextra
-Werror`.

The built executable is 935,064 bytes, SHA-256
`8863d4691b224aec15e43efa1015020a4f7c74dbb84a7ec8df998c1d0e9d3686`; the
installed Blue checksum matches. The immediate rollback copy remains at
`/storage/roms/.kiddos/kiddos-ui.pre-stabilization-20261209-155755-47317`,
SHA-256 `66f27f6af21b25ee73941e1bdbc1a1fe0880c1cd1053e2b345a27618dfb1d7e0`.
If a visual regression is found, Blue can restore it with:

```sh
KIDDOS_DEVICE=PRIVATE_DEVICE_ALIAS
ssh "$KIDDOS_DEVICE" 'set -eu; systemctl stop kiddos-home.service; cp -p /storage/roms/.kiddos/kiddos-ui.pre-stabilization-20261209-155755-47317 /storage/roms/.kiddos/kiddos-ui; sync; systemctl start kiddos-home.service; sleep 3; systemctl is-active kiddos-home.service; sha256sum /storage/roms/.kiddos/kiddos-ui'
```

Confirm the restored executable has the rollback hash above. The earlier
rollback entries in this handoff remain available for their corresponding
older builds.
Home, hardware, ConnMan, SSH and journal storage are active, both storage mounts
are healthy, no failed units exist and no MPV process remains. Blue is at normal
Home. No configuration, content or SD card was changed.

The owner has now physically accepted all eight requested overlay visual
checks. Alongside the nine previously reported functional passes, the video
overlay iteration is accepted. Its source and acceptance notes are being
committed separately from the new Home-header work.

Future usability work: conduct a system-wide navigation-hint review. The owner
identified outdated Start+Select exit instructions that should reference the
dedicated Home button where applicable. Do not broaden or redesign navigation
hints as part of the Home-header iteration. No factory image, candidate-v4 or
SD-card write was performed.

## Follow-up: approved Home header — December 9, 2026

The Home screen now uses the supplied transparent KiddOS badge at its original
3:1 aspect ratio. The clock remains centered and displays 12-hour time with
AM/PM. Existing Tabler move/select icons and KiddOS typography identify the
controller hints; Wi-Fi state and battery percentage occupy fixed-width
positions. Header colors come from the active theme palette across all eight
themes. The existing 2×2 content grid, artwork, tile appearance and navigation
were left intact. The boot logo is unchanged.

The owner selected US/Eastern for the household clock. Home reads the
validated `America/New_York` setting from
`/storage/.config/kiddos/home-timezone.conf`; this gives KiddOS the correct
local clock while leaving Blue's system timezone and network settings
unchanged. The clock layout test confirms a 22:13 UTC instant displays as
5:13 PM Eastern. The production-renderer preview sets Wi-Fi Off and still
renders the clock. Wi-Fi was not toggled on Blue, preserving the authorized SSH
connection.

The approved optimized badge is packaged as
`/storage/roms/.kiddos-ui-assets/kiddos-home-badge.png`. Factory source now
includes this mandatory runtime asset and seeds the Home timezone setting in
STORAGE. Development provisioning includes the same common UI asset and
timezone seed. No release or development image was built, and no SD card was
written.

Eight 720×720 previews were rendered from the production `drawHome()` and
`ArtworkGrid.cpp` implementations, using the approved badge, production
Tabler icons, Cabin font and all four existing development content samples.
Each preview uses Wi-Fi Off. Files and SHA-256 manifest are outside the
repository at
`~/Projects/Retro-Pixel-Pocket/Build-Workspace/build/home-header-previews/`:
`home-Blue.png`, `home-Purple.png`, `home-Green.png`, `home-Pink.png`,
`home-Red.png`, `home-Orange.png`, `home-Teal.png` and `home-Graphite.png`.

All 31 existing `device/working-ui/tests/run-*.sh` suites passed. The new
Home clock test, targeted deployment contract, badge/timezone packaging test,
four development provisioning tests and factory provisioning test passed;
`git diff --check` passed. The UI rebuilt for AArch64 with `-Wall -Wextra
-Werror`; output is 935,552 bytes, SHA-256
`9eab54cb992e6f911ab97b2c21a6e20e94db33b3bc4bd7520b3fb261c6cf73ce`.

The targeted deployment updated only the Home executable, approved badge and
Home timezone file. Blue's installed checksums match their source. KiddOS Home,
hardware, ConnMan, SSH and journal-storage services are active; there are no
failed systemd units, both storage filesystems are mounted, and no MPV process
is left running. The app remained in normal Home. The preserved UI rollback
executable is
`/storage/roms/.kiddos/kiddos-ui.pre-home-header-20261209-173612-52748`.
Before deployment the badge and timezone file were absent, and those absent
states are the rollback values. Restore the prior known-working overlay build
with:

```sh
ssh PRIVATE_DEVICE_ALIAS 'set -eu; systemctl stop kiddos-home.service; cp -p /storage/roms/.kiddos/kiddos-ui.pre-home-header-20261209-173612-52748 /storage/roms/.kiddos/kiddos-ui; rm -f /storage/roms/.kiddos-ui-assets/kiddos-home-badge.png /storage/.config/kiddos/home-timezone.conf; sync; systemctl start kiddos-home.service; sleep 3; systemctl is-active kiddos-home.service; sha256sum /storage/roms/.kiddos/kiddos-ui'
```

Confirm the restored executable SHA-256 is
`8863d4691b224aec15e43efa1015020a4f7c74dbb84a7ec8df998c1d0e9d3686`. No
private credential was stored in the repository or deployment artifacts.

The Home header is at the physical acceptance gate. Blue is available at
normal Home for the owner to evaluate the approved branding and alignment,
readability across themes, actual clock and status values, the clock with
Wi-Fi disabled, and preservation of the existing grid. No owner acceptance has
yet been recorded for the Home header. These source changes are uncommitted
pending physical feedback. Host free space remains 41 GiB, above the required
15 GiB floor. The original household SD cards, release worktree and existing
factory artifacts remain untouched.

## Priority follow-up: persistent development runtime updates — December 9, 2026

The owner rebooted Blue during physical review. The immutable candidate-v3
runtime-integrity service restored the original UI executable
(`e88c5b7ea09c1e0d5510163e3fc68738ec13aaaefa010ec133bdc7dc4cacddd5`); the
boot journal reported one recovered file. The behavior matched its factory
manifest. The prior Home-header deployment had written `/storage/roms` directly,
so its executable could not survive the next integrity pass. SYSTEM remained
read-only and was not modified.

The factory source now supports `authorized-runtime-updates-v1`. The immutable
SYSTEM inventory remains the recovery baseline. A private, root-owned mode-0600
manifest at `/storage/.config/kiddos/runtime-overrides.json` authorizes a fully
staged generation under `/storage/roms/.kiddos-runtime-updates`. Update scope is
limited to `.kiddos/kiddos-ui` and regular artwork/font files directly inside
`.kiddos-ui-assets`; hardware, Wi-Fi, emulator and progress runtimes remain
factory-owned. Boot verifies the entire generation before using any override.
Corrupt or incomplete updates fall back to the factory payload, which repairs
the live file through a flushed same-directory temporary file and atomic rename.
Promotion and rollback use atomic manifest replacement and directory fsync. An
interrupted pre-promotion generation remains inactive; after promotion, the
complete package is already available to boot recovery. The integrity service
is enabled and KiddOS Home remains ordered behind it.

The Blue deployment helper now feature-checks the installed verifier before
staging anything, then snapshots the current executable, badge, timezone and
active manifest. It stages both runtime files, validates their hashes, promotes
the manifest, and can restore the prior manifest and configuration if runtime
health checks fail. No credentials are stored in the helper. It was not run
against the old Blue image because its immutable verifier lacks the protocol.

The one-time intermediate-development image was built at
`~/Projects/Retro-Pixel-Pocket/Build-Workspace/build/intermediate-development-20261209-runtime-persistence-home-header/`.
It is a content-free 7,948,206,080-byte raw image, SHA-256
`384c55d17f6befeef493039268b6fdbb8c2a6965065afb7859cfaf696317243b`;
compressed SHA-256 is
`dddcac9e459b8bc758bbd19d7f1d9c835441e5dd6ce0b91a844553c44b7e25ad`.
The image includes the current video overlay, redesigned Home header, optimized
badge, US/Eastern clock setting, existing RetroArch display defaults, direct
mounted-device journal UUID verification, and persistent update-aware integrity
service. Factory validation reports 24 runtime files and no entertainment
content in GAMES. The immutable SYSTEM and content-free GAMES template passed
full filesystem checks and raw-image/compressed-image hash round-trip.

The reproducibility inputs are in that output directory:
`source-snapshot.tar.gz` (SHA-256
`c3e6b9819a8245da359977f37eec7927c96e09aaf926d90dea0405d4b64e17de`) and
`inputs/accepted-kiddos-ui` (SHA-256
`1f997f334dadd29fbb744c13f92d27b3f9fe44aaa7769c2e6507ca380afea2ca`). The
manifest pins the stock kernel, DTB and Wi-Fi module inputs. Existing factory
images and recovery artifacts were not overwritten.

Private development content and its three STORAGE configuration seeds are
separate at
`~/Projects/Retro-Pixel-Pocket/Build-Workspace/build/development-provisioning-20261209-persistence-home-header/`.
The package contains nine approved samples (Bubble Bobble plus artwork, Totoro,
the Yoshi playlist and Pokémon TV sample), assigns the four Home slots, and
does not duplicate the image or GAMES template. Its manifest pins the exact
content-free image and runtime inventory. No test media, artwork or credentials
were added to Git or the image. The package checksum list passed.

### Owner provisioning: disposable 8 GB test card only

No SD card has been written. Verify the image artifacts first, then identify
the disposable card by its stable whole-device by-id path and serial. Do not
select any household production card.

```sh
IMAGE_DIR="$HOME/Projects/Retro-Pixel-Pocket/Build-Workspace/build/intermediate-development-20261209-runtime-persistence-home-header"
PACKAGE_DIR="$HOME/Projects/Retro-Pixel-Pocket/Build-Workspace/build/development-provisioning-20261209-persistence-home-header"
cd "$IMAGE_DIR"
sha256sum -c SHA256SUMS
cd "$PACKAGE_DIR"
sha256sum -c SHA256SUMS
lsblk --json --bytes --paths --output NAME,TYPE,SIZE,TRAN,SERIAL,MODEL,RO,RM,LOG-SEC,MOUNTPOINTS,FSTYPE,PTTYPE,PARTTYPE,START
```

The Linux host's util-linux 2.42.4 does not expose an `lsblk` `SECTORS`
column. The guarded utility derives partition sector counts from byte sizes
and each partition's logical sector size. For this disposable native MMC card,
first run the read-only preflight against its verified identity:

```sh
CARD_BY_ID=/dev/disk/by-id/mmc-SU08G_0x237f9ad1
CARD_SERIAL=0x237f9ad1
sudo python3 "$HOME/Projects/Retro-Pixel-Pocket/KiddOS-Factory/tools/release-image/flash-test-card-linux.py" --preflight \
  "$IMAGE_DIR/kiddos-intermediate-development-2026-12-09.img" \
  384c55d17f6befeef493039268b6fdbb8c2a6965065afb7859cfaf696317243b \
  "$CARD_BY_ID" "$CARD_SERIAL"
```

The preflight checks the full image digest, live sysfs and udev transport
identity, card capacity and sector size, stable by-id resolution, mounts, and
partition layout. udev's set-valued `DEVLINKS` and tag properties are sorted
before comparison because their output ordering may vary between reads. Any
remaining preflight mismatch reports each field with expected and observed
values. Logical-sector validation compares the ioctl result independently to
both the `lsblk` scalar and the required 512-byte sector size. It opens the card
read-only and performs no writes. To write the disposable card after reviewing
the preflight result, run:

```sh
sudo python3 "$HOME/Projects/Retro-Pixel-Pocket/KiddOS-Factory/tools/release-image/flash-test-card-linux.py" \
  "$IMAGE_DIR/kiddos-intermediate-development-2026-12-09.img" \
  384c55d17f6befeef493039268b6fdbb8c2a6965065afb7859cfaf696317243b \
  "$CARD_BY_ID" "$CARD_SERIAL"
```

On the native SD reader, exit status 2 with
`VERIFIED_SAFE_REMOVAL_REQUIRED` means the complete write and read-back passed;
the reader does not support UDisks power-off, so follow its printed owner
intervention and remove only the identified disposable card. Reinsert it to
copy the private sample package before booting. Mount partitions 2 and 3 using
the same by-id prefix:

```sh
STORAGE_PART="${CARD_BY_ID}-part2"
GAMES_PART="${CARD_BY_ID}-part3"
udisksctl mount --block-device "$STORAGE_PART"
udisksctl mount --block-device "$GAMES_PART"
STORAGE_MOUNT="$(findmnt -rn -S "$(readlink -f "$STORAGE_PART")" -o TARGET)"
GAMES_MOUNT="$(findmnt -rn -S "$(readlink -f "$GAMES_PART")" -o TARGET)"
test "$(findmnt -n -o FSTYPE -T "$STORAGE_MOUNT")" = ext4
test "$(findmnt -n -o FSTYPE -T "$GAMES_MOUNT")" = exfat
cp -r "$PACKAGE_DIR/development-GAMES/." "$GAMES_MOUNT/"
install -m 600 "$PACKAGE_DIR/development-STORAGE/.config/kiddos/slots.conf" "$STORAGE_MOUNT/.config/kiddos/slots.conf"
install -m 600 "$PACKAGE_DIR/development-STORAGE/.config/kiddos/experience.conf" "$STORAGE_MOUNT/.config/kiddos/experience.conf"
install -m 600 "$PACKAGE_DIR/development-STORAGE/.config/kiddos/home-timezone.conf" "$STORAGE_MOUNT/.config/kiddos/home-timezone.conf"
sync
udisksctl unmount --block-device "$GAMES_PART"
udisksctl unmount --block-device "$STORAGE_PART"
```

### Runtime persistence acceptance on Blue — 2026-12-09

The owner flashed and read-back-verified the disposable image, installed the
nine private media files and three configuration seeds, booted Blue, and
connected it to Wi-Fi. The original household SD cards were not touched.

Initial checks passed: KiddOS Home, runtime integrity, hardware, ConnMan, SSH,
and journal-storage services were active; no failed units were reported.
STORAGE and GAMES were mounted read-write, Wi-Fi was online, and the integrity
verifier reported 24 factory runtime files with zero recovery. All nine media
hashes matched the development manifest. The slots and timezone seeds matched
their manifest hashes. KiddOS merged the installed featured items into
`experience.conf` on startup; its current contents select Bubble Bobble,
Totoro, Yoshi's Island, and the Pokémon season in Direct mode. That live
configuration was preserved.

The first deployment attempt stopped before manifest activation because its
timezone source and atomic destination were accidentally the same path. The
active UI, badge, timezone, and absent update manifest remained unchanged. The
deployment helper now uses distinct `.stage-<id>` and `.new-<id>` paths; the
deployment contract test passes. The failed attempt left an inactive,
unreferenced generation and staging artifacts on GAMES.

The corrected deployment activated generation
`20261209-210148-61761`. UI SHA-256 is
`1f997f334dadd29fbb744c13f92d27b3f9fe44aaa7769c2e6507ca380afea2ca`; badge
SHA-256 is
`8592c47c049f7ba593c031e3fe6e55faf3d0071381382c7d7ad8880a7f1ac33e`.
Pre-deployment UI, badge, and timezone snapshots remain on STORAGE/GAMES and
their hashes were verified. The prior update-manifest state was `ABSENT`.

Blue rebooted successfully (boot ID
`7715903b-ec5f-4965-9fde-00d92054b766`). Boot integrity verified 24 factory
files, recognized both authorized update files, and recovered zero files.
The live and generation UI/badge hashes remained correct, Home stayed active,
all six services were active, Wi-Fi reconnected, and both storage filesystems
remained mounted.

With the update active, the badge was deliberately corrupted; the integrity
service repaired it and logged `authorized updates 2; recovered 1`. The
manifest was then rolled back to `ABSENT`; the factory verifier reported zero
updates. A second deliberate badge corruption was repaired from the factory
payload and logged `authorized updates 0; recovered 1`. The final active
manifest is absent, the latest accepted UI and badge hashes are restored, and
the verifier reports 24 factory files with zero recovery. Home, integrity,
hardware, ConnMan, SSH, and journal-storage remain active; Wi-Fi is online and
STORAGE/GAMES are mounted. The disposable card is left in KiddOS Home for the
owner's physical interface acceptance. No further UI work or factory build
was started.

All 45 factory and handheld regression suites passed, along with the update
transaction test and the corrected deployment contract. The cross-compiled ARM64 UI is
935,552 bytes with SHA-256
`1f997f334dadd29fbb744c13f92d27b3f9fe44aaa7769c2e6507ca380afea2ca`. The
image's source snapshot records the exact current application, factory and
branding sources. Host free space is 37 GiB, above the required 15 GiB floor.
No candidate-v4, public release image, original SD card or shared-header
expansion was produced.
