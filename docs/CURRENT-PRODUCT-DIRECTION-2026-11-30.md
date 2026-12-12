# Retro KiddOS — Christmas Release Direction

_Updated: December 11, 2026_
_This document supersedes older roadmap and phase-gate statements for the
Christmas 2026 release._

## Product goal

Deliver two stable, fully populated Retro Pixel Pocket handhelds for
Christmas: **Blue and Purple**. Prioritize the child-facing experience,
content preparation, reliable saves/resume, safe updates, and a repeatable
manual SD-card workflow. The goal is a dependable family release, not a new
platform or infrastructure milestone.

Blue is the only development and incremental deployment device. Purple remains
untouched until the owner prepares and qualifies its final card. Green becomes
the dedicated development console after Christmas. Do not copy Blue's temporary
test collection or development configuration to Purple automatically.

## Accepted product baseline

The owner has physically accepted the following features on Blue. Preserve them
and do not repeat their acceptance checks unless a regression is reported:

- Home navigation and shared interface styling.
- Platform badges, theme-adaptive bezels, and original front box art.
- RetroArch hotkey corrections and the supported platform mappings.
- Gameplay Fit/Stretch, approved bezel geometry, effects, and color settings.
- Two-second Select-hold-to-Home behavior and normal short Select input.
- Music playback, progress, Pocket Mode, and the Pocket Mode Select-hold
  exception.
- Movie and TV playback, pause/resume, seeking, progress, and Select-hold exit.
- Parent PIN, content assignment, and existing progress/settings behavior.

The owner physically accepted the box art on Blue. The owner also accepted all
eight Pocket Mode checks for generation `20261210-222526-150403`. These are
closed items.

## Christmas runtime scope

KiddOS uses the existing vendor operating system and RetroArch/MPV runtime.
Keep the current supported systems only: Game Boy, Game Boy Color, Game Boy
Advance, NES, SNES, Sega Genesis/Mega Drive, Neo Geo Pocket, Neo Geo Pocket
Color, and FinalBurn Neo Arcade. Do not add platforms. Keep multiplayer out of
the Christmas release.

Children get a simple Home screen, artwork-backed category selection, direct
launch where assigned, and Choose & Play for valid installed content. Parent
Center remains PIN-protected. Parents configure the content already on each
card; the owner chooses the final entertainment content and assignments.

Game Assistance remains strict: exact ROM identity, supported platform/core,
and authentic pinned database data are required. No title-only matching or
invented cheats. The three-level controls were physically accepted on Blue at
generation `20261211-074459-168472`. A generated, integrity-pinned offline
catalog now includes the authentic Bubble Bobble record and exact matches
across supported console families. Newly covered core effects await physical
review; FBNeo remains excluded. See the
[catalog expansion report](overnight/2026-12-11-game-assistance-catalog-expansion.md).

## Deferred until after Christmas

Do not treat these as Christmas release blockers or start their implementation
tonight:

- Desktop Media Manager development.
- Independent factory image infrastructure development. A one-time Christmas
  release image and compact package are being produced with the existing,
  pinned build and provisioning tools under the owner's explicit
  authorization; this does not start a new factory-image program.
- Kernel, DTB, wireless driver, and permanent wireless power-management work.
- Multiplayer.
- Additional platform support.
- Green as a regular development target before it becomes the post-Christmas
  development console.

Record these backlog tasks for later: OS footprint reduction, compact
provisioning improvements, ZyperOS/plastron architecture research, and Desktop
Media Manager completion. Preserve existing kernel, wireless, multiplayer, and
factory research without extending it during Christmas stabilization.

## Development and deployment rules

- Preserve the accepted Blue runtime, content, saved progress, preferences, and
  rollback files.
- Use only the validated persistent runtime update path for a necessary Blue
  component correction. Confirm the current file hash, retain rollback, verify
  the installed hash, runtime integrity, services, storage, Wi-Fi, and SSH.
- Blue remains read-only. The owner has explicitly authorized one fresh,
  content-free Christmas image build and provisioning of the identified
  permanent 32 GB card only after full host validation. No other card write,
  reboot, candidate-v4, or change to Purple or Green is authorized.
- Do not bypass immutable runtime protection. If a component is outside the
  authorized update scope, record the dependency and leave it unchanged.
- Keep at least 15 GiB free on the host. Do not copy private ROMs or media into
  Git or release payloads.
- Treat automated tests and target probes as engineering verification, never
  as physical acceptance.
- Commit only reviewed intended changes. Do not push, merge, or publish without
  separate authorization.

## Christmas physical acceptance gate

Only the following physical checks remain outstanding:

1. Exercise representative gameplay on every supported platform. Do not
   repeat the physically accepted Arcade Fit/Stretch and bezel alignment
   checks absent a regression.
2. Complete full-length movie and full TV episode playback endurance checks.
3. Verify cold boot, audio and preference persistence, and normal wireless
   reconnect.
4. Independently qualify the final Blue and Purple cards with their own
   content, parent settings, saves, and playback progress.

The consolidated procedure and automated/physical evidence boundaries are in
[`2026-12-11-christmas-release-stabilization.md`](overnight/2026-12-11-christmas-release-stabilization.md).
The physically accepted Arcade presentation simplification is recorded in
[`2026-12-11-arcade-presentation-simplification.md`](overnight/2026-12-11-arcade-presentation-simplification.md).
