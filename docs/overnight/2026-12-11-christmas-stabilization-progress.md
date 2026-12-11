# Christmas release stabilization — progress record

Updated: December 11, 2026 (US/Eastern)
Branch: `stabilization/wifi-ssh-recovery-2026-12-08`
Device scope: Blue only; no SD-card writes, factory image builds, or reboots.

## Current checkpoint

- The owner physically accepted all seven Game Assistance checks on Blue at
  runtime generation `20261211-074459-168472`, including the three independent
  controls. This accepts the implementation and tested effects, not broader
  database coverage. See
  [`2026-12-10-game-assistance-audit.md`](2026-12-10-game-assistance-audit.md)
  for source coverage, the Bubble Bobble omission, and the proposed expansion
  approach.
- Bubble Bobble's exact-match `.cht` is in source but absent on Blue. Its
  database fixture and parser coverage remain; no legacy direct-copy update
  was added because the current immutable update policy does not authorize
  `.cht` updates. No file was installed outside the authorized mechanism.
- Blue's accepted UI is at runtime generation `20261211-074459-168472`, SHA-256
  `ba9b1d29cb1426791610ea4cc1ac5c08dce8720f053d5c00dbed208ee36a204b`.
  The owner reports all seven Game Assistance checks passed on this generation.
  No reboot or image build was performed.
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

No unresolved Game Assistance behavior defect remains after the owner's
physical acceptance. Catalog expansion and the Bubble Bobble target-data
omission remain separate exact-matching and integrity-policy work.

## Physical acceptance still pending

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

## Follow-up after Game Assistance acceptance

The owner reported all seven Game Assistance checks passed on Blue at
generation `20261211-074459-168472`. The accepted implementation, regression
tests, and acceptance/coverage documentation are committed as
`a54ab0c244fb0b73ac9f1a14903a4298592dcb95`. That commit and the five
previously accumulated accepted commits were pushed to the current branch's
origin remote. The Bubble Bobble source file remains absent on Blue; its
coverage and integrity-safe integration proposal are recorded in the audit.
No image was built and no SD card was written.
