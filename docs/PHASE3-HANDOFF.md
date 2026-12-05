# KiddOS Phase 3 handoff

## Starting baseline

- Worktree: /home/hawk/Projects/Retro-Pixel-Pocket/KiddOS-release-christmas-2026
- Branch: release/christmas-2026
- Baseline commit: 6613d79fd81c1fb3c4e7a7c14ebb4e2caca8f849
- Phase 2 commits:
  - e787580 — Phase 2 runtime controls, single-player runtime, and multiplayer
    exclusion.
  - 3a1e151 — reproducible stock-image builder, first-boot provisioning, and
    wireless recovery.
  - 54af6a9 — incremental deployment and verified transfer workflow.
  - e06a301 — remove investigation-only network logging from the game runtime.
  - The final documentation/acceptance commit is the branch tip containing
    this handoff; see git log -5 --oneline.
- Phase 2 physical component acceptance on Blue is complete. See
  docs/PHASE2-ACCEPTANCE-2026-12-05.md.
- The original development worktree and multiplayer research are preserved.
  Network-only diagnostic source was retained in local stash
  0c705118c67a8a7c30c06445109a0ceaf55f8ef4; do not apply it to product source
  without a scoped requirement.

## Current implementation

- The frontend is a native SDL/C++ application under device/working-ui.
  Application owns navigation and launches games, movies, TV, and music via
  the service layer. Christmas runtime navigation/build inputs contain no
  multiplayer implementation.
- Game launch is in services/GameLauncher.*. Movie and TV launch are in
  services/MovieLauncher.* and services/TVShowLauncher.*; shared evdev pause,
  seek, hold-repeat, and MPV pause-overlay behavior is in
  services/MediaPlaybackGamepad.hpp.
- MPV uses SDL video output, the kiddos_guard ALSA PCM, saved resume state,
  evdev controller input, and native MPV OSD. Do not switch back to DRM or
  enable MPV SDL gamepad input without measured evidence and an approved change.
- device/hardware-service owns brightness, volume, mute, and the Home hold.
  Shared policies/protocol/settings stores are in device/shared. Audio settings
  persist at /storage/.config/kiddos/audio.conf; brightness persists at
  /storage/.config/kiddos/brightness.conf.
- The shared SD data layout is documented in
  docs/SD-CARD-DATA-CONTRACT-v1.md. Parent assignments and catalogs refer to
  media under the KiddOS media partition; preserve relative-path/data-contract
  compatibility.
- The image workflow is in tools/release-image. It accepts explicit pinned
  stock image and validated Aircrack module inputs. No full image build or
  physical boot is part of the accepted Phase 2 baseline.

## Build, deploy, and tests

- UI build script: device/working-ui/build-kiddos-ui.sh; accepted ARM64 output
  is ../Build-Workspace/build/arm64/kiddos-ui.
- Hardware service build: make -C device/hardware-service; regression tests:
  make -C device/hardware-service test.
- Shared policy tests:
  bash device/shared/tests/run-shared-control-tests.sh.
- Frontend tests are individual device/working-ui/tests/run-*.sh scripts.
  Exclude multiplayer test scripts, which were intentionally removed from this
  release branch, and network-diagnostic stash artifacts.
- Other focused checks:
  bash device/working-ui/tests/deploy_kiddos_ui_incremental_test.sh,
  PYTHONDONTWRITEBYTECODE=1 python3 tools/release-image/tests/build_safety_test.py,
  bash tools/release-image/tests/retroarch-input-regression-test.sh, and
  bash tools/release-image/tests/seed-gamepad-profile-test.sh.
- Incremental deploy defaults to checksum comparison, skips unchanged managed
  files, chunks large changed files, verifies staged/install checksums, and
  does not restart services for a no-op. Set KIDDOS_DEVICE in the local
  environment. Use
  bash device/working-ui/deploy-kiddos-ui.sh deploy; an explicit full deploy
  is the same command with --full. Do not store device addresses or credentials
  in the repository.
- Image build inputs must be supplied with KIDDOS_STOCK_IMAGE and
  KIDDOS_AIRCRACK_MODULE. Full image builds require explicit owner approval.
  Observe the builder’s disk/RAM preflight, two-worker compression/cache limits,
  marked scratch retention, and cross-worktree build lock.

## Blue snapshot at closeout

- Installed UI SHA-256:
  fbe2d980bff2a202c62968afb79d1785347fedee9ddfbf4bae591f3682677013.
- Installed hardware service SHA-256:
  b68e3e7293c7dacda9dc562a0c73dc708453c137a5dfa52358738f292f8795e2.
- KiddOS UI, hardware service, ConnMan, SSH, and wireless-health timer were
  active; no MPV process was running. Media storage was read-write with about
  20 GiB available and no recent exFAT/MMC/I/O errors in the inspected log.
- Persisted audio was left muted (volume=35, maximum=40); the ALSA playback
  path was OFF and the guard closed. The final UI-only incremental deployment
  removed test-only network logging; it transferred 385,816 bytes in 17 chunks,
  skipped 19 unchanged files, and retained the prior UI rollback copy. No
  reboot or network change was made.

## Known constraints and outstanding release gates

- Only the already integrated single-player systems are in scope; GB/GBC game
  inputs are the accepted profile. Additional systems require product selection.
- Playback evidence supports the 720×720 H.264/AAC SDL path and short/staged
  TMNT tests. Full-length movie and unaltered full-episode endurance remain
  unverified.
- The pause UI Lua helper was unused and removed from Blue; pause UI is native
  MPV OSD through the shared IPC controller.
- START+SELECT remains the legacy exit fallback and may require a double chord.
- The supplied microSD card was logically repaired and passed filesystem
  verification, but its physical reliability is unknown. 64 GB replacement
  cards are a target assumption, not a confirmed purchase.
- Aircrack module provenance and checksum are pinned; clean-room module rebuild
  is not claimed because exact stock kernel build inputs are incomplete.
- The Wi-Fi USB reset correlated with display teardown is deferred. Do not
  repeat wireless/kernel/driver investigations without new evidence and scope.
- Phase 2 acceptance does not close these Christmas release gates:
  full movie/episode endurance; clean image build and boot; first-boot identity
  and storage provisioning; final wireless fallback/reboot validation; audio
  persistence across cold boot; three-device provisioning/acceptance; final
  storage integrity and release regressions.

## Development workflow and restrictions

Follow this worktree’s AGENTS.md: complete authorized implementation,
automated checks, incremental build/deployment, checksum and health validation,
then provide one consolidated owner handoff. Do not request routine
button-by-button confirmations. The owner evaluates freely and returns
consolidated feedback. Only coordinate individually for safety, destructive
actions, controlled reproduction, or consequential approval.

Use Blue only unless the owner explicitly authorizes another device. Do not
reboot, flash/repair storage, alter the kernel, wireless driver, router, or
Purple/Green during ordinary implementation. Keep playback muted during
unattended tests. Do not build full images without approval; do not run
unbounded builds or broad cleanup. Preserve recovery images, existing
investigation artifacts, and the original development worktree. Do not merge,
push, or tag without authorization.
