# 2026-12-12 — Story playback for audiobook playlists

- Added an opt-in `playback_mode=story` setting to existing Music playlists;
  playlists without the setting retain Music behavior.
- Added per-playlist atomic Story progress, five-second checkpoints, one-time
  ten-second resume rewind, sequential chapter playback, and 15-second D-pad
  seeking. Graceful app shutdown also saves Story progress.
- Added SD-card setup and single-file/multi-chapter examples to the contract
  and working UI guide.
- Host test suites and desktop/ARM64 builds passed. The owner subsequently
  confirmed all eight physical Story acceptance criteria on Blue, including
  the corrected Now Playing D-pad hint layout. Runtime provenance and the
  ARM64 checksum are recorded in the Christmas runtime acceptance addendum.

## 2026-11-29 — Music inactivity dimming deployment fix

- Confirmed the hardware-service source already sets the backlight to `1`
  after 15 seconds of inactivity on the Now Playing screen.
- The handheld was running a stale hardware-service binary.
- Rebuilt with:
  `make -C device/hardware-service CXX=aarch64-linux-gnu-g++`
- Deployed with:
  `./device/working-ui/deploy-kiddos-ui.sh hardware-deploy`
- Verified the installed binary SHA-256:
  `d1f9493797456f0f0b3147f44da4f571b0876a4a61e56113aff083c70635b0cd`
- Device test passed: after 15 seconds idle, brightness drops to `1`;
  pressing any button restores brightness to `99`.
- Rollback backup retained on RPPBLUE:
  `/storage/.config/kiddos/retropixel-server.pre-deploy-20261129-153927`

This fixes and verifies the existing Now Playing inactivity dimming behavior.
It does not claim that inactivity dimming is implemented across every KiddOS
screen.
