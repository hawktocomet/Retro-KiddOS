# Christmas release stabilization — progress record

Updated: December 11, 2026 (US/Eastern)
Branch: `stabilization/wifi-ssh-recovery-2026-12-08`
Device scope: Blue only; no SD-card writes, factory image builds, or reboots.

## Current checkpoint

- Game Assistance audit completed against Blue's actual 50-game library and
  installed cheat data. See
  [`2026-12-10-game-assistance-audit.md`](2026-12-10-game-assistance-audit.md).
- Exact GB/GBC matches with installed data: Kirby's Dream Land and Game & Watch
  Gallery 3. Target-side probes confirmed Parent Center availability and
  per-game auto-load file generation. Easy Mode is currently Off and neither
  title has a saved cheat selection. In-game effects remain for physical
  acceptance.
- Bubble Bobble's exact-match `.cht` is in source but absent on Blue. Its
  database fixture and parser coverage remain; no legacy direct-copy update
  was added because the current immutable update policy does not authorize
  `.cht` updates. No file was installed outside the authorized mechanism.
- Blue's UI remains at the last accepted deployment generation
  `20261210-222526-150403`, SHA-256
  `c659792c7f9bc4725e67fdcd16a0a5dff3a6729f95038ef4aab01a5886ebea41`.
  No implementation deployment or reboot was performed during this audit.
- Passive health: KiddOS Home, hardware service, ConnMan, SSH, and runtime
  integrity services are active; `/storage` and `/storage/roms` are mounted;
  RetroArch and MPV are stopped. GAMES has about 4.0 GiB free. The persistent
  runtime verifier reported 24 factory files verified and 95 authorized
  updates; one file was recovered during the last recorded run.
- Host free space: 36 GiB, above the 15 GiB floor.

## Completed overnight work

- Updated current product direction, roadmap, historical phase supersession
  notes, and the physical acceptance gate for two-device Blue/Purple delivery.
- Completed the Game Assistance source/data/core/path audit and exact-target
  Parent Center and launch-preparation probes. Added source parser tests for
  the exact Kirby and Game & Watch codes; preserved strict MD5 matching.
- Ran all 37 working-UI regression runners, all 12 Python and 3 shell
  release-image test scripts, hardware-service tests, and shared audio/control
  tests. Generated 96 actual 720×720 Select-hold overlay frames across eight
  themes.
- Cross-compiled the current ARM64 KiddOS UI. Its hash matches both Blue and
  the previous Build-Workspace artifact; no runtime deployment was needed.
- Reviewed the accumulated source/art/document changes. ROMs, movies, music,
  TV episodes, credentials, generated screenshots, and build outputs are not
  part of the intended source commit. Host-only gameplay screenshots and
  generated scratch artifacts remain uncommitted.
- Prepared the manual card backup/provisioning and physical acceptance docs.
  No final content was selected and no SD card was written.
- Source baseline commit is `b728b3f15fefdfd5f448ab7d2cc7cadf60a194c0`;
  the separate documentation commit records the handoff. No push, merge,
  tag, release publication, image build, or Blue reboot was performed.

No new runtime defect was demonstrated by the software audit. The only
unresolved mismatch is the owner's physical report of empty Game Assistance
lists; target-side list probes did find two verified entries, so physical
screen and effect checks remain necessary.

## Physical acceptance still pending

- Game Assistance effects on Kirby's Dream Land and Game & Watch Gallery 3.
- Representative play on all supported platforms, including vertical Arcade.
- Full-length movie and TV episode playback endurance.
- Cold boot, audio/preferences persistence, and ordinary Wi-Fi reconnect.
- Independent qualification of the final Blue and Purple cards.

See [`2026-12-11-christmas-release-stabilization.md`](2026-12-11-christmas-release-stabilization.md)
for the detailed test matrix, device snapshot, known limits, provisioning
workflow status, and current release blockers.

The owner has already accepted the Home/shared interface, badges and bezels,
box art, RetroArch hotkey corrections, gameplay Fit/Stretch and bezel
behavior, Select-hold exit, music and Pocket Mode, movies, and TV playback.
These remain closed unless a new regression is reported.
