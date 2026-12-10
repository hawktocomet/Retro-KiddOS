# KiddOS overnight interface handoff — December 10, 2026

## Status

The overnight interface changes are implemented in source and deployed to Blue
through the authorized persistent runtime update mechanism. Automated checks,
ARM64 builds, production-renderer previews, a target RetroArch shader startup
probe, and passive post-deployment service checks completed. **Physical
acceptance of the new behavior remains pending.** Blue was left at normal Home.

No factory image was built, no SD card was written, and Blue was not rebooted.
Purple and Green were not accessed. The original Christmas release worktree
and saved game/media progress were not modified.

## Phase results

### Phase 1 — Universal navigation

- A shared 2,000 ms Select hold monitor is used in Home, content browsing,
  Parent Center, games, music, movies, and TV playback. It triggers once per
  hold; a fresh hold requires a release. An on-screen progress indicator is
  shown where there is room.
- Short Select presses remain available to the game. Game exit uses the
  existing graceful RetroArch exit path; media resume data continues through
  the existing playback paths.
- B exits music, movies, and TV playback; it remains Back in menus and an
  ordinary game input during gameplay. A pauses/resumes video.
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
effect, screen size, and Game Boy palette. Platform choices come from the
existing registry; the Genesis and Mega Drive aliases share their core profile.
Defaults preserve the accepted GB/GBC colorization and LCD behavior. Available
effects are Clean, Soft, LCD Grid, Scanlines, and lightweight CRT. Available
sizes are Maximum Fit, Integer Scaling, and Fill Square Screen. Palette choices
are GBC Colorized, Classic Green, and Grayscale. Profiles are stored separately
from per-game save/progress data. The Parent Center preview uses the production
settings renderer.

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
controller symbols. Hold Select → Home is used where useful; video shows A
Pause and B Exit; music retains Pocket Mode guidance. Obsolete Start+Select and
dedicated Home-button exit instructions were removed from active UI surfaces.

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
`/storage/roms/.kiddos-runtime-updates/20261210-003556-82127`

| Component | Active SHA-256 |
| --- | --- |
| KiddOS UI | `e3c3b04e3b5d20d71f129a41cabeda64e58a66526e97595b207a10445ba2260d` |
| Home badge | `8592c47c049f7ba593c031e3fe6e55faf3d0071381382c7d7ad8880a7f1ac33e` |
| Minimal bezel | `906d6b3b1a01f3a6ccee63cbe8d3e7bf3271dc1a45fcf282595a787145990322` |
| Active override manifest | `9cfddb38151fba0bdf8ef98a542096ebc4d7c6a058901a6eae4b68957f24538f` |

To roll back this generation from the Arch host, set the authorized SSH alias
and run the following. This restores the prior authorized manifest, reapplies
its runtime files, removes the bezel asset that was absent before this update,
and restarts Home. It does not reboot Blue:

```sh
export KIDDOS_DEVICE=kiddos-blue
ssh "$KIDDOS_DEVICE" 'set -eu
/usr/libexec/kiddos-runtime-integrity --rollback-update /storage/.config/kiddos/runtime-overrides.json.rollback-20261210-003556-82127
systemctl restart kiddos-runtime-integrity.service
rm -f /storage/roms/.kiddos-ui-assets/kiddos-minimal-bezel.png
systemctl restart kiddos-home.service
sha256sum /storage/roms/.kiddos/kiddos-ui /storage/roms/.kiddos-ui-assets/kiddos-home-badge.png
systemctl is-active kiddos-home.service kiddos-runtime-integrity.service
'
```

The known prior UI rollback copy is
`/storage/roms/.kiddos/kiddos-ui.pre-ui-update-20261210-003556-82127`
(SHA-256 `8a4d7fcd251f602ac334a995548840de71c76d7fa6b3e82984064e1ec7f87cba`).
The prior badge copy has SHA-256
`8592c47c049f7ba593c031e3fe6e55faf3d0071381382c7d7ad8880a7f1ac33e`. The
rollback manifest is
`/storage/.config/kiddos/runtime-overrides.json.rollback-20261210-003556-82127`.

## Physical acceptance checklist

Review the deployed experience on Blue. These checks remain pending until the
owner provides consolidated feedback:

- Universal Select hold: Home, each category, Parent Center submenus, and
  playback return Home after about two seconds; it triggers once until release.
- Short Select still behaves normally in menus and gameplay. Repeated holds,
  a Select hold with other buttons, and releasing after Home do not select or
  launch unintended content.
- B backs through menus, exits music/movie/TV playback to Home, and remains a
  normal game control. A pauses/resumes video. Resume timestamps, TV episode
  progress, and game saves remain intact.
- Start+Select no longer exits KiddOS. Pressing in the brightness slider does
  not exit Home, while its brightness function remains available.
- Browse representative square/portrait/wide game and media artwork across
  Home and selection screens; compare fit and complementary backgrounds.
- In Parent Mode, preview each per-platform setting, confirm persistence after
  leaving/reopening Parent Center, and review the available effects and bezel
  with representative games. Confirm existing GB/GBC colorization and LCD
  grid remain correct.
- Review assistance availability for Bubble Bobble and a catalog-matched GB or
  GBC title; only verified catalog entries should appear.
- Review the 8-theme/screen previews above. Check music Pocket Mode only under
  the existing owner-coordination procedure; verify the display is restored
  before returning Blue.

## Remaining work / backlog

- Physical acceptance of this overnight iteration is outstanding. Do not treat
  target shader initialization or renderer previews as owner acceptance.
- Hardware-service source change requires a supported immutable-integrity
  authorization path before the service itself can be updated. The current UI
  ignores its legacy Home event as a containment measure.
- Cheat catalog coverage remains limited to six exact GB/GBC revisions; no
  Bubble Bobble entry is verified.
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
