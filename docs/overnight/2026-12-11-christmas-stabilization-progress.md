# Christmas release stabilization — progress record

Updated: December 11, 2026 (US/Eastern)
Branch: `stabilization/wifi-ssh-recovery-2026-12-08`
Device scope: Blue only; no SD-card writes, factory image builds, or reboots.

## Current checkpoint

- The owner physically accepted all seven Game Assistance hierarchy and
  behavior checks on generation `20261211-074459-168472`. That acceptance
  remains valid. The separate pinned-database expansion is deployed to Blue
  as generation `20261211-130553-181558`; its target audit and pending cheat
  effect checks are recorded in
  [`2026-12-11-game-assistance-catalog-expansion.md`](2026-12-11-game-assistance-catalog-expansion.md).
- The catalog now provides 25/50 exact usable matches in Blue's test library,
  including Bubble Bobble. Seven exact code selections were verified through
  target launch preparation and activation-file generation. In-game effects
  still need owner testing. NGP has no usable upstream code values; FBNeo
  Arcade remains excluded pending exact set metadata and activation proof.
- Blue's current UI is at runtime generation `20261211-130553-181558`, SHA-256
  `e0e6e28b0cdfd91713520a2bb6fd68a555828b612d349c907a52961a4e5fc2ec`.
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
- Cross-compiled the current ARM64 KiddOS UI; its hash matches Blue's deployed
  executable. The catalog package is pinned and validated against its compiled
  trust header.
- Reviewed the accumulated source/art/document changes. ROMs, movies, music,
  TV episodes, credentials, generated screenshots, and build outputs are not
  part of the intended source commit. Host-only gameplay screenshots and
  generated scratch artifacts remain uncommitted.
- Prepared the manual card backup/provisioning and physical acceptance docs.
  No final content was selected and no SD card was written.
- Source baseline commit is `b728b3f15fefdfd5f448ab7d2cc7cadf60a194c0`;
  the separate documentation commit records the handoff. No push, merge,
  tag, release publication, image build, or Blue reboot was performed.

No unresolved Game Assistance hierarchy or persistence defect remains after
the owner's physical acceptance. Catalog expansion coverage and exact in-game
effects are separate acceptance items.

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
origin remote. At that checkpoint Bubble Bobble data was still absent on Blue;
the following catalog-expansion update supersedes that state. No image was
built and no SD card was written.

### Pinned cheat catalog expansion

The catalog and matching ARM64 UI were deployed through the authorized
runtime-update mechanism as generation `20261211-130553-181558`. The catalog
and cheat blob digests are
`9c0cd76b83e4e2b786d56c192d5a4a16e3657964a603d2b7dea3383a6589dd58` and
`114e85369485f18d191dc26d0893daf99481829c688508481d62215f2939a3f3`;
the executable digest is
`e0e6e28b0cdfd91713520a2bb6fd68a555828b612d349c907a52961a4e5fc2ec`. All
226 content, artwork, preference and progress hashes recorded before the
update still match. Home, runtime integrity, hardware, ConnMan, SSH and both
storage mounts are healthy; no game or media process is running. Blue is at
Home. These implementation, catalog, test and documentation changes remain
within the authorized source-control update; exclude private and generated
scratch files from the project record. The owner has not accepted the newly
exposed cheat effects, and they remain unverified.
