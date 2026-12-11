# Phase 2 acceptance — December 5, 2026

## Status

The product owner approved Phase 2 implementation and physical component
acceptance on Blue. All 16 owner-performed checks below passed. This accepts the
Phase 2 implementation; it does not pass the separate Christmas release
qualification gates listed later in this document.

## Physical acceptance on Blue

| # | Check | Result |
|---:|---|---|
| 1 | Movie/TV pause indicator appears and reflects pause state | PASS |
| 2 | Pause indicator remains visible for the tested pause period | PASS |
| 3 | Seeking while paused preserves pause feedback | PASS |
| 4 | Resume removes pause feedback immediately | PASS |
| 5 | Hold-to-seek works | PASS |
| 6 | Brightness rocker inward hold returns Home | PASS |
| 7 | Movie/TV volume and mute operate safely | PASS |
| 8 | Movie/TV playback resumes from saved position | PASS |
| 9 | Brightness changes in fixed 10% increments | PASS |
| 10 | Game mute does not activate RetroArch fast-forward | PASS |
| 11 | Game unmute restores volume without a loud spike | PASS |
| 12 | Game Home gesture returns Home and preserves progress | PASS |
| 13 | Ordinary game controls work | PASS |
| 14 | Music volume, mute, and Home gesture work | PASS |
| 15 | Wired headphone volume, mute, and logical-zero silence work | PASS |
| 16 | Legacy START+SELECT exit remains functional | PASS |

The owner confirmed the legacy exit chord can require two chord taps. It remains
a fallback while the brightness inward hold is the primary Home gesture.

## Automated verification

Final closeout ran the following source regression suites successfully:

- 16 KiddOS frontend regression runners, including navigation, Parent Center,
  PIN, GB/GBC mapping, multiplayer-free runtime architecture, media playback
  workflow, SDL/MPV configuration, pause overlay IPC, music, and Wi-Fi helper
  policy.
- Hardware service make test: brightness policy, volume policy, music screen
  timeout, and persistent brightness settings.
- Shared controls suite: audio cap/mute/route restoration, persisted audio
  settings, and Home gesture/debounce policy.
- Incremental deployment test: checksum comparison, no-change behavior, chunk
  sizing, one-call installed checksum snapshot, zero transfers, and no service
  restart.
- Six image-builder resource-safety tests, RetroArch input regression, and
  first-boot profile seeder regression.
- git diff --check and shell syntax checks for deploy, boot, image-builder,
  wireless recovery, and first-boot scripts.

No full firmware image was built during closeout. Automated results do not
replace the owner’s physical acceptance above.

## Blue deployment snapshot

- KiddOS UI SHA-256:
  fbe2d980bff2a202c62968afb79d1785347fedee9ddfbf4bae591f3682677013
  (matches the ARM64 build artifact and the installed UI).
- Hardware service SHA-256:
  b68e3e7293c7dacda9dc562a0c73dc708453c137a5dfa52358738f292f8795e2
  (matches the ARM64 build artifact and installed service).
- KiddOS UI, hardware service, ConnMan, SSH, and wireless-health timer are
  active. No MPV process was running at closeout.
- /storage/roms and /storage/.update were mounted read-write from the media
  partition; approximately 20 GiB was free. The inspected recent kernel log
  contained no exFAT/MMC/I/O error lines.
- Persisted audio state was set to muted=true, preserving logical volume 35%
  and parent maximum 40%. After the hardware service reloaded policy, ALSA
  Playback Path was OFF and the shared output guard was closed.
- The unreferenced deployed
  /storage/.config/kiddos/mpv-pause-indicator.lua was verified by exact path,
  regular-file type, and SHA-256, then removed. No source, binary, or image
  builder references it.
- A final ARM64 rebuild removed test-only gameplay network logging from the
  release runtime. Incremental deployment transferred only the UI executable
  (385,816 bytes in 17 verified chunks), skipped 19 unchanged files, retained
  rollback, and completed in 26 seconds. Accepted user-facing behavior was not
  changed.

The UI service was active with no player at closeout. Home is the expected idle
screen; no remote input or screen capture was used.

## Playback evidence and limits

- The historical Totoro SDL baseline played 120.04 seconds to EOF with no
  reported output, decoder, or delayed-frame drops and approximately 1.2 ms
  maximum A/V skew. The identical 720×720 H.264/AAC clip performed materially
  worse through DRM.
- Through the actual KiddOS SDL path, the owner tested TMNT S01E02 for 60
  seconds and five minutes. The output-drop count remained at its single
  startup drop; decoder and delayed-frame drops remained zero, A/V skew was
  near zero, and temperatures stayed below 63°C.
- Seeking near the end of S01E02 and then reaching EOF advanced to S01E03.
  An unaltered full episode and a full-length movie have not completed
  endurance validation.

## Remaining Christmas release qualification gates

These gates remain open and must not be represented as passed:

1. Full-length movie endurance.
2. Unaltered full-episode TV endurance.
3. Clean firmware image build and physical boot.
4. First-boot storage provisioning and unique device identities.
5. Final wireless recovery and reboot validation.
6. Audio safety and settings persistence across cold boots.
7. Independent provisioning and acceptance on Blue, Purple, and Green.
8. Final storage-integrity and release-regression checks.

The bundled Blue card’s physical reliability remains unproven; reputable
replacement cards are still planned. Multiplayer remains excluded from the
Christmas runtime. The wireless USB reset correlated with display teardown is
deferred; the existing recovery/health guard remains in place.

The December 7 factory first-boot reliability investigation produced a new
image candidate at `build/factory-release/20261207-firstboot-reliability/`.
Provisioning recovery, resize ordering, wireless startup continuity, persistent
diagnostics and image validation pass on the host. The candidate has not been
flashed; first-boot Home, normal cold boot and repeat fresh-install acceptance
remain pending with the owner.

## Current commit series

- e787580 — Add Phase 2 runtime controls and exclude multiplayer.
- 3a1e151 — Add reproducible stock image and wireless recovery workflow.
- 54af6a9 — Make KiddOS deployment incremental and verifiable.
- e06a301 — Remove investigation logging from game runtime.

See docs/PHASE3-HANDOFF.md for the Phase 3 starting baseline and build/test
procedures.

## December 9 video presentation and overlay extension

The original 16 physical checks above remain accepted for the behavior that
was tested. This stabilization adds Y-button video presentation cycling and a
shared KiddOS movie/TV playback overlay. Those new behaviors have passed
focused automated tests, ARM64 compilation, 720×720 implementation previews,
and headless IPC command checks against Blue's packaged MPV. The change is
deployed to Blue with the original executable retained for rollback. These new
behaviors have **not** been physically accepted on Blue.

Owner evaluation remains pending for Fit → Stretch → Crop → Fit cycling,
artwork/layout, startup and resume fading, pause/resume, seek and held-seek
visibility, progress updates, and video behavior alongside the existing volume
and brightness controls. The video UI deployment and passive service/storage
checks do not replace these physical checks.

## December 9 MPV launch-option correction

Owner testing found a launch regression in both Movies and TV: the installed
MPV 0.35.0-UNKNOWN does not support `--sub-fonts-dir`. The option was removed;
the KiddOS Cabin OSD/ASS typography declaration remains, with no dependency on
the EmulationStation theme directory. The complete shared Movie and TV launch
vectors pass host assertions and a comparison against Blue's actual MPV option
table. Actual Movie and TV sample media both initialized SDL video output and
H.264 decoding on Blue. The corrected executable is deployed with rollback
preserved. At that point, overlay interaction, Y-button cycling and the rest of
the physical acceptance checklist remained pending; see the later physical
review below.

## Follow-up: video overlay visual refinement — December 9, 2026

The owner physically reviewed the deployed video experience. Movie and TV
launch, unobstructed playback after the timeout, persistent pause controls,
seeking and progress feedback, held seeking, Y-button Fit → Stretch → Crop
cycling, movie timestamp resume and TV episode progress all passed. The only
reported failure was overlay appearance and typography; the requested visual
refinement is now deployed for review. Do not ask the owner to repeat the nine
passed functional checks unless the visual review exposes a new playback issue.

The shared renderer now loads the selected theme through the existing
`ThemeSettingsStore` and `ThemePalette`, including correct RGB-to-ASS color
ordering. It uses the existing Tabler movement icon in the view chip, rounded
Cabin title/artwork containers, a themed missing-art fallback, consistently
spaced controller badges and a rounded KiddOS music-style progress track. The
overlay remains an MPV OSD layer and does not resize the video. No playback
controls or MPV command-line options changed.

## Current acceptance and Christmas gate update — December 11, 2026

The owner has physically accepted all eight Pocket Mode checks on Blue for
generation `20261210-222526-150403`. This records the pocketed Select-hold
suppression, cancellation/reset and fresh-press behavior, the retained switch
entry/wake behavior, and state-aware hints. The approved 50-game box art and
supplied platform/bezel visual assets have also been accepted. The owner has
separately accepted the video-overlay visuals, Game Boy viewport/hold
correction, and Fit/Stretch scaling. These component acceptances do not pass
the final Christmas image or independent Blue/Purple qualification.

The owner has also accepted all seven Game Assistance physical checks on Blue
for generation `20261211-074459-168472`, including the independent Master Easy
Mode, per-game assistance, and individual-cheat controls. Broader database
coverage and the Bubble Bobble target-data omission remain separate work; they
do not reopen acceptance of the three-level implementation.

The current release gates remain:

1. **Full media endurance:** complete a full-length movie and an unaltered full
   TV episode through the KiddOS playback path.
2. **Final image construction and boot:** build the release image and complete
   owner-controlled readback, first boot, resize/provisioning, normal cold boot,
   and repeat fresh-install checks. The 2026-12-07 release candidate has not
   been physically flashed; the separately authorized intermediate
   development image does not substitute for final-image acceptance.
3. **Provisioning and identity:** verify release-owned storage seeds and unique
   device identities on the final image and on each household device.
4. **Wireless and reboot:** complete final-image wireless recovery/reconnect
   and reboot checks. Runtime-update persistence, recovery, and rollback passed
   on the intermediate development image. Gameplay Wi-Fi interruptions remain
   correlated with display power teardown; the permanent kernel-level fix is
   deferred, with the existing userspace recovery guard retained.
5. **Audio cold boot:** verify persisted audio safety settings after cold boot
   on the final image. Runtime volume/mute behavior has prior physical
   acceptance on Blue.
6. **Three-device installation:** independently provision and accept Blue,
   Purple, and Green. Only Blue has been used for development; Purple and Green
   remain untouched.
7. **Final integrity and regression:** run storage-integrity and release
   regression checks against the final packaged artifact.

Outstanding owner review on the current development runtime is narrower:

- Normal Music/Movie/TV Select-hold exits, B Back versus playback behavior,
  and context-specific hints across the expanded shared-header screens.
- Universal Select hold and Start+Select/brightness-slider behavior across
  menus, Parent Center, and games, without repeating already accepted Game Boy
  or Pocket Mode checks.
- Representative gameplay and per-platform Fit/Stretch, bezel orientation,
  shaders, palettes, controls, and save/resume across supported systems. The
  50-game library is test content; it is not evidence that every game or core
  has passed.
- Game Assistance's accepted three-level behavior is closed. Authentic cheat
  catalog coverage remains limited to the currently curated exact-match ROM
  revisions; the Bubble Bobble file exists in source but is absent from Blue's
  authorized runtime data pending an approved data packaging path.

The front-box-art acceptance is recorded in
[`CONTENT-ARTWORK-STANDARD.md`](CONTENT-ARTWORK-STANDARD.md); the Pocket Mode
acceptance and rollback generation are recorded in
[`overnight/2026-12-11-music-pocket-select-hold-correction.md`](overnight/2026-12-11-music-pocket-select-hold-correction.md).

Sixteen 720×720 previews (movie and TV under all eight themes) were generated
from `renderVideoOverlayAss()` and the existing private test footage. They are
in `~/Projects/Retro-Pixel-Pocket/Build-Workspace/build/video-overlay-previews/`
and are not repository or release artifacts. Focused playback/overlay,
MPV-launch, movie-resume, music-transport, music-workflow, theme-palette and
architecture regression runners passed. Blue's MPV option compatibility check
again accepted all 42 generated movie/TV arguments.

The ARM64 executable SHA-256 is
`8863d4691b224aec15e43efa1015020a4f7c74dbb84a7ec8df998c1d0e9d3686` and the
same hash is installed on Blue. The pre-deployment executable is retained at
`/storage/roms/.kiddos/kiddos-ui.pre-stabilization-20261209-155755-47317`,
SHA-256 `66f27f6af21b25ee73941e1bdbc1a1fe0880c1cd1053e2b345a27618dfb1d7e0`.
Home, hardware, ConnMan, SSH and journal storage are active; `/storage` and
`/storage/roms` are mounted, there are no failed systemd units, and no MPV
process remains. No device configuration or SD card was changed.

The owner has now physically accepted all eight requested visual checks for
the video overlay. Together with the previously reported nine functional
passes, the video overlay iteration is accepted. A separate system-wide
navigation-hint usability pass is still future work: review outdated
Start+Select instructions and use the dedicated Home button where applicable.
No broader hint redesign is included here. No factory image, candidate-v4 or
SD-card write was performed.
in `~/Projects/Retro-Pixel-Pocket/Build-Workspace/build/video-overlay-previews/`
and are not repository or release artifacts. Focused playback/overlay,
MPV-launch, movie-resume, music-transport, music-workflow, theme-palette and
architecture regression runners passed. Blue's MPV option compatibility check
again accepted all 42 generated movie/TV arguments.

The ARM64 executable SHA-256 is
`8863d4691b224aec15e43efa1015020a4f7c74dbb84a7ec8df998c1d0e9d3686` and the
same hash is installed on Blue. The pre-deployment executable is retained at
`/storage/roms/.kiddos/kiddos-ui.pre-stabilization-20261209-155755-47317`,
SHA-256 `66f27f6af21b25ee73941e1bdbc1a1fe0880c1cd1053e2b345a27618dfb1d7e0`.
Home, hardware, ConnMan, SSH and journal storage are active; `/storage` and
`/storage/roms` are mounted, there are no failed systemd units, and no MPV
process remains. No device configuration or SD card was changed.

The owner has now physically accepted all eight requested visual checks for
the video overlay. Together with the previously reported nine functional
passes, the video overlay iteration is accepted. A separate system-wide
navigation-hint usability pass is still future work: review outdated
Start+Select instructions and use the dedicated Home button where applicable.
No broader hint redesign is included here. No factory image, candidate-v4 or
SD-card write was performed.

## Superseding release status — December 11, 2026

The historical December 5 release-gate list above is superseded by
[`overnight/2026-12-11-christmas-release-acceptance.md`](overnight/2026-12-11-christmas-release-acceptance.md)
and the consolidated Christmas stabilization handoff. Christmas delivery is
now two stable, fully populated handhelds (Blue and Purple); Green becomes the
post-Christmas development device. Media Manager work, independent factory
image development, kernel/driver modernization, permanent wireless hardware
corrections, multiplayer, and additional platforms are deferred. The
December 11 overnight work did not build an image, write a card, reboot Blue,
or modify Purple or Green.

The owner has since physically accepted the Home/shared UI, supplied visual
assets and box art, RetroArch shortcut corrections, gameplay display settings,
Select-hold exit, Music/Pocket Mode, Movie, and TV playback. Those accepted
checks are not reopened by this historical checklist. Remaining physical
qualification is listed in the current acceptance plan; Game Assistance
effects have since passed on Blue at generation `20261211-074459-168472`.
Platform coverage, vertical Arcade, full-length media endurance,
cold-boot/persistence, wireless reconnect, and independent Blue/Purple
qualification remain outstanding.
