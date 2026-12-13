# KiddOS overnight interface handoff — December 10, 2026

## Status

The overnight interface changes are implemented in source and deployed to Blue
through the authorized persistent runtime update mechanism. Automated checks,
ARM64 builds, production-renderer previews, a target RetroArch shader startup
probe, and passive post-deployment service checks completed. **Physical
acceptance of the full Christmas experience remains pending.** The Game Boy
viewport and Select-hold corrections, standardized Fit/Stretch scaling,
supplied platform/bezel artwork, 50-game box art, and Pocket Mode correction
have been physically accepted in their documented scopes. Blue was left at
normal Home.

The owner has also physically accepted the 50-game front box-art update,
generation `20261211T012400Z-boxart`. The original artwork sources, tile
geometry, themes, and badges remain unchanged by subsequent work.

Media playback exit corrections are deployed. All eight Pocket Mode checks
passed on Blue. The accepted Select-hold correction is active at generation
`20261210-222526-150403`, UI SHA-256
`c659792c7f9bc4725e67fdcd16a0a5dff3a6729f95038ef4aab01a5886ebea41`.
Rollback details are in
[`2026-12-11-music-pocket-select-hold-correction.md`](2026-12-11-music-pocket-select-hold-correction.md).

No factory image was built, no SD card was written, and Blue was not rebooted.
Purple and Green were not accessed. The original Christmas release worktree
and saved game/media progress were not modified.

## Physical acceptance corrections — follow-up

The follow-up source build was deployed to Blue through the authorized
persistent updater at generation
`20261210-091246-97098`. The currently installed UI is
`74eeffba14df39640c4c09989bed356bbfdba24e9fd527347397836513e93965`; the
previous UI (`e3c3b04e3b5d20d71f129a41cabeda64e58a66526e97595b207a10445ba2260d`)
was retained for rollback. Blue is at Home with runtime integrity, hardware,
ConnMan, SSH, and both storage mounts healthy. No image was built and no SD card
was written.

- RetroArch 1.20.0's actual Blue autoconfig binds Select to
  `input_enable_hotkey_btn` and Start to `input_exit_emulator_btn`, while their
  normal gameplay mappings are Select 12 and Start 13. The updated launcher
  creates sanitized per-launch copies of both Blue controller profiles,
  disables the hotkey and exit bindings, and leaves normal mappings intact.
  Factory profiles and validation also disable the chord.
- The movie/TV hold card is now shared with menus and gameplay. RetroArch gets
  five native 720×720 overlay pages (idle bezel, then 25/50/75/100% hold-card
  progress); `OVERLAY_NEXT` advances one page per launcher poll. Release cycles
  back to the bezel-only page. Menus and music use the same renderer and
  geometry. Existing 2-second, once-per-hold exit policy is unchanged. A
  pocketed music session keeps the hardware switch watcher active without
  forcing display restoration.
- A Blue direct RetroArch run reported KMS output resolution 720×720 and
  Gambatte geometry 160×144 with aspect 1.111. It loaded the generated
  full-screen overlay and produced a screenshot showing the 100% hold card.
  The RetroArch screenshot file was 720×540, so that capture verifies the
  overlay layer and core startup but does not establish the panel's complete
  bezel-to-viewport fit. Actual physical scaling and orientation acceptance is
  still required. No game input was sent; save loading and autosave were
  disabled for the probe. The test wrote one RetroArch history entry, which
  was removed while preserving the prior entry.
- **Probe recovery note:** the first direct test omitted
  `stdin_cmd_enable=true`, and the corrected test's stdin `QUIT` was not
  honored. The probe was terminated by its 12-second hard timeout, and Home
  was restarted. Blue became unreachable during this test; the owner restored
  it physically. After reconnecting, the authorized deployment completed and
  all post-deployment checks passed. No reboot or recovery action was initiated
  by the development host.
- Bezel-on profiles now force core-provided aspect fitting and disable integer
  or square-fill scaling while retaining the saved screen-size preference.
  Parent Mode skips the disabled size row and keeps effects and GB palettes
  independently editable. Eight themed hold-card previews and five actual
  bezel/hold pages are in
  `~/Projects/Retro-Pixel-Pocket/Build-Workspace/previews/select-hold-overlay/`.
- Standard selection headers show D-pad Move and A Select. The media exit
  follow-up removes B-to-exit from playback and uses the shared two-second
  Select hold for Music, Movies, and TV; B remains Back in menus. Pocket Mode's
  eight physical checks passed at generation `20261210-222526-150403`. Broader
  normal-playback exit and cross-screen hint acceptance remains outstanding in
  this handoff.
- The Bubble Bobble ROM is an exact match for the USA/Europe, revision 0 GB
  record. The source catalog and pinned upstream `.cht` file now include its
  31 entries. The file is absent on Blue and cannot be added through the
  installed updater allowlist; no integrity bypass was used. See the updated
  game assistance audit.

Focused tests and the ARM64 build passed. Remaining physical checks include the
Start+Select and brightness-slider behavior, universal hold/release on
non-pocket menu and media screens, representative non-GB gameplay profiles,
and Game Assistance listing/effects. Game Boy viewport alignment and
hold-cancellation behavior are already accepted.

## Gameplay Select-hold overlay visual correction — generation 20261210-094038 (superseded)

The gameplay hold-card renderer uses the active KiddOS theme panel, accent,
and text colors, matching the in-app hold card and progress accent. A release
state correction now selects the hidden gameplay overlay page instead of
leaving a zero-fill card on screen. The existing 2-second hold policy is
unchanged; gameplay overlay progress is rendered in 5% increments across 21
visible fill states.

The renderer regression generated 176 actual 720×720 frames across all eight
themes and checked that each 50% frame contains that theme's accent color in
the progress fill. Output:
`~/Projects/Retro-Pixel-Pocket/Build-Workspace/previews/select-hold-game-theme-fix/`.
Select-hold policy tests passed, and the AArch64 UI build succeeded with SHA-256
`b7e248af5481181e3b0ddde661ac3050f45e1da817748671e80b4fc01a626509`.

Blue was initially unreachable, then reconnected. Persistent deployment
generation `20261210-094038-98655` succeeded with the existing rollback
mechanism. It preserved the prior UI (`74eeffba14df39640c4c09989bed356bbfdba24e9fd527347397836513e93965`), badge, bezel, hardware service, and authorized update manifest. The new active override manifest SHA-256 is
`e105b7e53d4fe39d6fa6fcdc1cc98cfcdf09f049607b80692abf914755041f1a`.
Home, runtime integrity, hardware, ConnMan, and SSH are active; both storage
mounts are present; ConnMan is online; and no MPV or RetroArch process was
active in the final passive check. The journal showed a brief game and music
session ending during the deployment window; their initiator is unknown, and
no playback remained active at handoff. Physical review of the theme color and
gameplay progress fill remains pending.

## Phase results

### Phase 1 — Universal navigation

- A shared 2,000 ms Select hold monitor is used in Home, content browsing,
  Parent Center, games, music, movies, and TV playback. It triggers once per
  hold; a fresh hold requires a release. An on-screen progress indicator is
  shown where there is room.
- Short Select presses remain available to the game. Game exit uses the
  existing graceful RetroArch exit path; media resume data continues through
  the existing playback paths.
- Select hold is the intentional exit during music, movies, and TV playback;
  B remains Back in menus and an ordinary game input during gameplay. A
  pauses/resumes video.
- Start+Select is no longer a KiddOS exit shortcut. The UI ignores the legacy
  brightness-slider `HOME` event, so pushing the slider cannot exit Home;
  brightness and Pocket Mode behavior remain otherwise unchanged.
- Regression tests cover hold timing/release behavior and controller policy.

**Deployment limitation:** the updated hardware service was cross-compiled but
was not installed. Blue's immutable runtime allowlist does not authorize
`/storage/roms/.kiddos/retropixel-server`; the first deployment attempt was
rejected before replacing any live component. The source change remains
reproducible, and the deployed UI safely ignores the old service's legacy
`HOME` event. Updating the hardware service requires a future factory
integrity-policy change; immutable `SYSTEM` files were not changed and runtime
integrity was not bypassed. The installed service checksum remains
`b7798907ca044ea1cad9e130900a4dc0ccd0524729adfc4de2435eb5e24f8c24`.

### Phase 2 — Artwork presentation

Home's accepted 2×2 grid geometry is unchanged. Artwork uses aspect-preserving
contain fitting, complementary active-theme backgrounds for unused space,
rounded corners, and consistent spacing. This accommodates square music
covers, portrait video art, and variable game art without stretching or
unnecessary cropping.

Before/after renders from the KiddOS production renderer are in:

- `~/Projects/Retro-Pixel-Pocket/Build-Workspace/build/overnight-artwork-before/`
- `~/Projects/Retro-Pixel-Pocket/Build-Workspace/build/overnight-artwork-after/`

Each directory contains 80 PNG renders.

### Phase 3 — Parent Mode game visual settings

Parent Center now has persistent per-platform profiles for bezel, screen
effect, screen scaling, and Game Boy palette. Platform choices come from the
existing registry; the Genesis and Mega Drive aliases share their core profile.
Defaults preserve the accepted GB/GBC colorization and LCD behavior. Available
effects are Clean, Soft, LCD Grid, Scanlines, and lightweight CRT. Available
scaling modes are Fit and Stretch. Integer Scaling was removed; existing
`integer` values migrate to Fit. Bezel geometry is loaded
from the manifest-generated catalog, and one viewport resolver now supplies
both Parent Mode previews and gameplay configuration. Palette choices are GBC
Colorized, Classic Green, and Grayscale. Profiles are stored separately from
per-game save/progress data. The Parent Center preview uses the production
settings renderer and shared resolver.

Clean is the no-shader setting. The four shader presets were checked on Blue
using the target RetroArch launch/render path: `soft`, `lcd`, `scanlines`, and
`lightweight-crt` each initialized successfully. This is an automated target
compatibility check, not physical owner acceptance of their appearance.

### Phase 4 — Gameplay bezels

The original, minimal, transparent 720×720 bezel is included in the runtime
assets and factory packaging source. It defaults Off. When enabled, it uses
unused margins while preserving gameplay aspect ratio and does not impose
unnecessary scaling. No third-party overlay artwork was added.

### Phase 5 — Cheats and Game Assistance

The audit is recorded in `docs/overnight/2026-12-10-game-assistance-audit.md`.
Matching uses exact ROM hash, platform/core, region, and revision. Six verified
catalog entries currently cover four GB and two GBC revisions. Bubble Bobble's
test ROM hash (`11c49d405eef2174d9c14682204bb458`) has no catalog match; no codes
were guessed. Other uncovered supported platforms correctly report no verified
assistance. Automated tests cover catalog parsing, exact matching,
per-game persistence, and launch-file generation; cheat effects were not
verified in-game.

### Phase 6 — Navigation hints

Shared hints reflect screen-specific behavior and prioritize recognizable
controller symbols. Playback uses the accepted two-second Select-hold exit
progress overlay. Video shows state-aware A Pause/Play, D-pad Seek, Y View,
and Select Hold Exit; TV also shows L/R Episode. Music retains Pocket Mode
guidance. B remains Back in menus.
Obsolete Start+Select and dedicated Home-button exit instructions were removed
from active UI surfaces.

## Integrated validation

- Passed all 33 `device/working-ui/tests/run-*.sh` scripts, the shared-control
  test runner, three release-image shell tests, and ten release-image Python
  tests. Focused navigation, header, media, game-assistance, integrity-update,
  and deployment-contract tests were rerun after their related changes.
- The KiddOS UI and hardware service both cross-compiled for ARM64. The UI
  deployed hash is `e3c3b04e3b5d20d71f129a41cabeda64e58a66526e97595b207a10445ba2260d`.
  The hardware-service build hash is
  `16b2024033fd49fc8732922b5762914b8d43fcde914f563eb397b8431fd01587`; it was
  intentionally not installed due to the immutable allowlist limitation above.
- Generated 152 actual 720×720 production-renderer previews (19 screen/context
  samples × 8 themes):
  `~/Projects/Retro-Pixel-Pocket/Build-Workspace/build/overnight-interface-previews/`.
- Generated 16 actual 720×720 video-overlay previews (8 themes × movie/TV):
  `~/Projects/Retro-Pixel-Pocket/Build-Workspace/build/overnight-video-previews/`.
- Preview renders were reviewed for clipping, overlap, theme consistency, and
  video-overlay layout. They are renderer output, not device photographs.
- Blue's passive post-deployment checks showed Home, runtime integrity,
  hardware, ConnMan, and SSH services active; `/storage` and `/storage/roms`
  mounted; ConnMan online; and Home running with no MPV or RetroArch process.
  Integrity reported `verified 24 factory runtime files; authorized updates 3;
  recovered 2`.
- Blue test content remained available. No unattended playback was left running.
- Host free space at handoff: 36 GiB, above the 15 GiB minimum.

## Blue deployment and rollback

Active persistent generation:
`/storage/roms/.kiddos-runtime-updates/20261210-094038-98655`

| Component | Active SHA-256 |
| --- | --- |
| KiddOS UI | `b7e248af5481181e3b0ddde661ac3050f45e1da817748671e80b4fc01a626509` |
| Home badge | `8592c47c049f7ba593c031e3fe6e55faf3d0071381382c7d7ad8880a7f1ac33e` |
| Minimal bezel | `906d6b3b1a01f3a6ccee63cbe8d3e7bf3271dc1a45fcf282595a787145990322` |
| Active override manifest | `e105b7e53d4fe39d6fa6fcdc1cc98cfcdf09f049607b80692abf914755041f1a` |

To roll back this generation from the Arch host, set the authorized SSH alias
and run the following. This restores the prior authorized manifest, reapplies
its runtime files, and restarts Home. It does not reboot Blue:

```sh
export KIDDOS_DEVICE=PRIVATE_DEVICE_ALIAS
ssh "$KIDDOS_DEVICE" 'set -eu
/usr/libexec/kiddos-runtime-integrity --rollback-update /storage/.config/kiddos/runtime-overrides.json.rollback-20261210-094038-98655
systemctl restart kiddos-runtime-integrity.service
systemctl restart kiddos-home.service
sha256sum /storage/roms/.kiddos/kiddos-ui /storage/roms/.kiddos-ui-assets/kiddos-home-badge.png /storage/roms/.kiddos-ui-assets/kiddos-minimal-bezel.png
systemctl is-active kiddos-home.service kiddos-runtime-integrity.service
'
```

The known prior UI rollback copy is
`/storage/roms/.kiddos/kiddos-ui.pre-ui-update-20261210-094038-98655`
(SHA-256 `74eeffba14df39640c4c09989bed356bbfdba24e9fd527347397836513e93965`).
The badge and bezel rollback copies retain their prior accepted hashes. The
rollback manifest is
`/storage/.config/kiddos/runtime-overrides.json.rollback-20261210-094038-98655`.

## Outstanding physical acceptance checks

The owner has already accepted the Home header, video-overlay visuals, Game
Boy viewport and Select-hold correction, Fit/Stretch scaling, supplied visual
assets, 50-game box art, and the eight Pocket Mode checks. Do not ask for those
checks again without a reported regression. Remaining checks are:

- Universal Select hold: Home, each category, Parent Center submenus, and
  playback return Home after about two seconds; it triggers once until release.
- Short Select still behaves normally in menus and gameplay. Repeated holds,
  a Select hold with other buttons, and releasing after Home do not select or
  launch unintended content.
- B remains Back in menus and is not a playback exit; the two-second Select
  hold exits normal Music, Movies, and TV playback with accurate hints and
  saved progress. A continues to pause/resume video.
- Start+Select no longer exits KiddOS. Pressing in the brightness slider does
  not exit Home, while its brightness function remains available.
- In Parent Mode, preview each per-platform setting, confirm persistence after
  leaving/reopening Parent Center, and review the available effects and bezel
  with representative games. GB geometry and existing GB/GBC colorization/LCD
  behavior have prior physical acceptance; platform-wide gameplay coverage is
  still incomplete.
- Game Assistance listing/effects: Bubble Bobble's authentic cheat file is not
  present in Blue's authorized runtime data, so that check is blocked until it
  is packaged through an approved data path. No unverified codes should appear.
- Review shared headers and contextual hints on Music, selection, Start,
  Parent Center, and settings screens. The accepted Home header does not cover
  every expanded shared-header context.
- Validate wireless reconnect behavior after gameplay/display transitions as
  part of final release acceptance. Do not exercise the Pocket Mode power
  switch again; its eight checks have passed.

## Remaining work / backlog

- Full Christmas acceptance is outstanding. Target shader initialization and
  renderer previews are not physical acceptance.
- Hardware-service source change requires a supported immutable-integrity
  authorization path before the service itself can be updated. The current UI
  ignores its legacy Home event as a containment measure.
- Cheat catalog coverage remains limited to seven exact GB/GBC revisions. The
  authentic Bubble Bobble data is in source but not Blue's installed data;
  cheat-list and effect testing is pending the next authorized package.
- Post-Christmas backlog only: OS footprint reduction, compact provisioning
  improvements, ZyperOS/plastron architecture research, and Desktop Media
  Manager completion. None was started overnight.
- No factory image build, candidate-v4 generation, SD-card operation, release
  acceptance, or deployment to Purple/Green was performed.

## Source checkpoints

- `df8bda3f54d87d4a61b4c59edfcf6a2254b8b817` — Stabilize KiddOS handheld and
  persistent factory updates.
- `37ed53d0102cea39d7c32c58920aa1b40ea91c39` — Keep Blue deployment within
  authorized runtime paths.

These commits are local on
`stabilization/wifi-ssh-recovery-2026-12-08`; they have not been pushed.

## Game Boy bezel first-stage deployment — December 10, 2026

The first deployment included only the Game Boy asset. The catalog generator
reads `viewports.json`; its GB opening is `(0, 36, 720, 648)`. Bezel mode
selects RetroArch's custom viewport and disables integer scaling while
retaining the saved non-bezel screen-size preference. Parent Mode preview uses
the same approved PNG and scaled opening coordinates.

Blue's persistent runtime generation is now
`/storage/roms/.kiddos-runtime-updates/20261210-101351-101161`:

| Component | SHA-256 |
| --- | --- |
| KiddOS UI | `7bf70fc12ad2948ff8b6527eb6a5a86b8be7d87e3a08b2f5ae497c43ff985769` |
| Game Boy bezel | `932702c2ca938e535582d6f1d049bafdc22ace538bed4ee8d7cdf257f5992703` |
| Active override manifest | `ead963c0846cd15183a25bba8ead63adfbeba335c9f705157b997253f3c4d18f` |

The previous UI rollback copy is
`/storage/roms/.kiddos/kiddos-ui.pre-ui-update-20261210-101351-101161`;
the previous runtime manifest is
`/storage/.config/kiddos/runtime-overrides.json.rollback-20261210-101351-101161`.
The Blue-reported RetroArch version is 1.20.0 (Dec 2 2025), and the display
mode is 720×720. The initial automated Bubble Bobble probe interrupted SSH
connectivity; the owner restored Blue, and the subsequent frame capture
(`/tmp/kiddos-gb-bezel-probe/frame.png`, SHA-256
`f73b50ee20e87f96920b4d29e11549c61c86603a7614ab76356dde8cf1afc095`) was
physically reviewed. The owner has since confirmed the Game Boy bezel passes
physical alignment testing.

The host-rendered Parent Mode Game Boy preview was included in the earlier
152-screen set. That preview is visual design evidence only; the owner’s
physical check established target alignment.

## Approved bezel collection continuation — December 10, 2026

Integrated all 11 approved PNGs from `design/kiddos-bezels/` using the same
RetroArch custom viewport mechanism. Each image remains 720×720, and its
transparent opening coordinates come directly from `viewports.json`. Game
launch and Parent Mode preview use the generated catalog. Bezel mode overrides
screen scaling without changing the saved scaling choice; shader and Game Boy
palette settings remain independent. Arcade has a saved horizontal/vertical
choice because its supported registry has no installed arcade ROMs from which
to infer orientation. Master System artwork is packaged, but Master System is
not currently a supported KiddOS launch platform and was not added as one.

Blue’s current persistent generation is
`/storage/roms/.kiddos-runtime-updates/20261210-112926-105379` with 14
authorized runtime files. The update manifest is
`/storage/.config/kiddos/runtime-overrides.json` (SHA-256
`957c515595f37280293ce412a4098654aeca1720dac0a6b23e90d0a70ba4e12f`). UI
SHA-256 is `dc3d635750d5a9df857f1aa00e2aac69db24b5774836f00ddeda4837cd8f3828`.
The installed gameplay asset checksums are:

| Asset | SHA-256 |
| --- | --- |
| GB | `932702c2ca938e535582d6f1d049bafdc22ace538bed4ee8d7cdf257f5992703` |
| GBC | `8280ba485534c698afad7d15f4f6d91adac31a035753d50b3028c885cf34901c` |
| GBA | `6ae006c80e4cd56c3f96a67123eebdd49cffae4b7aa20d3908b0915e03490952` |
| NES | `c50fa8bee0b1fe6273ea22186cc4097603d9ff84f8f43caf0a9488da2564f3bf` |
| SNES | `f2c4d27c9f1ff3c0abceb2d80a1de2acd7aee6b831affc0320834ef4e8e50ad0` |
| Master System | `2a45f8fc04a2cf6236549fa61b71975bc1e0b9b8496045c08727f4147d666c86` |
| Genesis | `2861991198626f83c990bf5e2bfa144e004264f68916b7b5ba2a5f31c11e91fd` |
| Neo Geo Pocket | `a534aec17352b97c2e869f8da81df5f5d97fd92b2813149e0bda01416d285e40` |
| Neo Geo Pocket Color | `22d31430a7c4c5f2e222852ed928e5b1b5a2cbdbe0adda067bf8f0304582b452` |
| Arcade horizontal | `67e27d12808321bed021d9d2aa3ecf3b45f37e9ea771d93581912196b4c712ae` |
| Arcade vertical | `8084b22f7afe53aa0853266400c41c1165150ede2bd3c4ff6ba748f89bbdcb1a` |

The persistent deployment also retained rollback copies for the UI, badge,
generic bezel, and each gameplay asset using the suffix
`.pre-ui-update-20261210-112926-105379`. The previous manifest rollback path
is `/storage/.config/kiddos/runtime-overrides.json.rollback-20261210-112926-105379`.

The deployment initially exposed an SSH argument-splitting defect that caused
the installer to enumerate only the first bezel key. Although integrity had
installed all manifest entries, I corrected the installer to derive and
validate the complete key list from its staged checksum state, extended the
deployment regression test, and redeployed. The successful final run printed
checksums and rollback locations for every asset. Runtime integrity reported
14 authorized files and recovered 11 on its first application, then verified
the next run with zero recoveries.

The actual Parent Mode renderer produced 168 720×720 previews covering 21
representative screens across all eight themes, including both Arcade
orientations, at
`~/Projects/Retro-Pixel-Pocket/Build-Workspace/previews/bezel-gb-parent/`.
Automated coverage passed for bezel geometry, artwork packaging, factory and
development provisioning, runtime update/recovery/rollback, display-profile
persistence, Parent Center navigation, launch viewport generation, and
deployment key coverage. The ARM64 UI executable cross-compiled successfully.
Blue’s Home, runtime-integrity, hardware, ConnMan, and SSH services are active;
storage mounts are healthy, KiddOS UI is running, and RetroArch is not running.
No reboot, image build, or SD-card write was performed. Host free space is
37 GiB.

The owner subsequently confirmed the supplied platform icons and bezel assets
work on Blue, and the 50-game test library was installed. Physical acceptance
of those supplied visual assets is recorded in
[`2026-12-10-approved-visual-assets-integration.md`](2026-12-10-approved-visual-assets-integration.md).
Representative gameplay compatibility and every per-platform profile are not
thereby established. Game Boy bezel alignment is physically accepted as
recorded below.


## Game Boy viewport and Select-hold correction — latest, December 10, 2026

Blue's owner physically tested and accepted the Game Boy bezel alignment and
Select-hold cancellation/restart corrections. Target framebuffer evidence and
the measured RetroArch root cause are documented in
[`2026-12-10-gameplay-corrections.md`](2026-12-10-gameplay-corrections.md), with
the local 720×720 evidence captures retained outside the Git/release payload
because they include gameplay imagery.

RetroArch 1.20.0-UNKNOWN's GL path placed the configured 720×648 custom viewport
at `y=0..647` with the default vertical bias, leaving the approved opening's
last 36 rows empty. The runtime now sets viewport X/Y bias to 1.0 when a valid
bezel viewport is enabled. Actual target captures show gameplay output from
`y=36` through `y=683`, matching the approved GB opening.

The Select policy waits 300 ms before showing progress and returns Home at
2000 ms from key down. RetroArch's relative overlay ring is paced at 50 ms per
page to avoid the stale/coalesced state seen with 20 ms command updates. Target
framebuffer captures showed hidden → 0–100% → hidden and a fresh 0% state on the
next hold. The owner confirmed the behavior physically.

Persistent generation `20261210-143924-114714` is active (14 authorized runtime
files). UI SHA-256 is
`b1e00bbe66d393f10ef6b9b89869af79d38998887d4515c67fbc6fd4a882ea0e`. Rollback
paths are `/storage/roms/.kiddos/kiddos-ui.pre-ui-update-20261210-143924-114714`
and `/storage/.config/kiddos/runtime-overrides.json.rollback-20261210-143924-114714`.
Post-deployment checks found Home, runtime integrity, hardware, ConnMan, SSH,
and storage active. Blue was left at Home. No image build, SD write, or reboot
was performed.

## Display scaling standardization — latest, December 10, 2026

Parent Mode uses only Fit and Stretch for Games, Movies, and TV Shows. Fit
maximizes content while preserving intended proportions. Stretch fills the
720×720 display without cropping. Game bezels override scaling through the
manifest viewport while retaining the saved Fit/Stretch preference. Movies and
TV use the same resolver and MPV properties with independently persisted
category preferences. See
[`2026-12-10-gameplay-display-settings.md`](2026-12-10-gameplay-display-settings.md)
for configuration, compatibility, validation, deployment, and rollback
details.

ARM64 build `99b29ec7f549e442cd507c9b34cdace8e87cd80def6a412e001bd12c67761b89`
is deployed as persistent generation `20261210-154140-121860`. The authorized
rollback executable and runtime manifest are documented in
[`2026-12-10-gameplay-display-settings.md`](2026-12-10-gameplay-display-settings.md).
All focused game, media, Parent Mode, MPV argument, and playback control tests
passed. Actual preview output contains 216 720×720 Parent Mode images across
eight themes and 16 movie/TV overlay images. The first integrity service run
reported one recovery; the follow-up verifier reported zero. Home, integrity,
hardware, ConnMan, SSH, journal storage, and both storage mounts are active.
Blue was left at Home. Host free space is 36 GiB. No image build, SD write, or
reboot was performed. The owner reports that the standardized scaling works;
physical acceptance for this iteration is recorded as passed.

## Music Pocket Mode Select-hold correction — December 11, 2026

Select hold-to-Home and its progress overlay are suspended and reset while
Music Pocket Mode is active. Leaving Pocket Mode requires a fresh Select press;
normal two-second exit behavior is unchanged for Music, Movies, TV, and games.
Pocketed music hints show L/R Tracks and Wake Screen, while other pocketed
screens show only Wake Screen. The existing power-switch Pocket Mode mechanism
was not changed or physically exercised during this deployment.

Generation `20261210-222526-150403` is active with the UI hash recorded above.
Focused tests and the ARM64 build passed. Runtime integrity, Home, hardware,
ConnMan, SSH, journal storage, and both storage mounts were healthy after
deployment. Blue was left at Home; physical acceptance of this correction is
pending. Box-art generation `20261211T012400Z-boxart` remains physically
accepted and was not changed. No image build, SD write, or reboot was performed.
