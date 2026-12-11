# Game Library and Slot Management

## Overview

KiddOS discovers games and media directly from the SD card beneath
`/storage/roms`. The SD card is the source of truth for media files, folder
organization, and artwork. The native C++ Parent Center manages assignments;
it does not upload, move, or delete content.

The native reader and slot manager are implemented in
`device/working-ui/services/LibraryData.cpp` and
`device/working-ui/services/LibraryData.hpp`.

## Game discovery and eligibility

The native game reader scans these directories when a compatible core is
installed and readable:

- `gb/` and `gbc/` — `.gb`/`.gbc` files or ZIP archives, using Gambatte.
- `gba/` — `.gba` or ZIP archives, using mGBA.
- `nes/` — `.nes` or ZIP archives, using FCEUmm.
- `snes/` — `.sfc`, `.smc`, or ZIP archives, using Snes9x.
- `genesis/` and `megadrive/` — `.gen`, `.md`, `.bin`, `.smd`, or ZIP
  archives, using Genesis Plus GX.
- `ngp/` and `ngpc/` — `.ngp`/`.ngc` files or ZIP archives, using Beetle
  NeoPop.
- `arcade/` — `.zip` or `.7z` sets, using FinalBurn Neo.

A game must have adjacent artwork with the same filename stem. Supported
artwork extensions are `.png`, `.jpg`, and `.webp`, with PNG preferred,
then JPG, then WebP. Extension matching is case-insensitive.

Ambiguous extensions are interpreted from their platform directory. The
preferred core names are candidates; only an installed, readable candidate
enables that platform in Parent Center. Blue's firmware contains readable
AArch64 builds of all seven preferred candidate cores. Core presence is
verified; representative gameplay performance and Arcade set/revision/BIOS
compatibility remain game-specific and pending physical evaluation.

## Other media discovery

- Movies are individual files directly inside `movies/`. Supported formats
  are `.mp4`, `.mkv`, `.avi`, `.mov`, and `.m4v`. Each requires adjacent
  same-stem `.png` or `.jpg` artwork.
- Music playlists are immediate child directories of `music/`. Each requires
  `cover.jpg` or `cover.png` and at least one supported audio track. Tracks
  may be nested; they are not independently assignable. Individual track
  artwork may be stored beside an audio file as
  `<audio filename>.cover.jpg` or `<audio filename>.cover.png` (for example,
  `Track 01.mp3.cover.jpg`). Embedded MP3 APIC and FLAC PICTURE images are
  extracted to a local cache when practical. The playlist cover is the fallback.
- TV shows are immediate child directories of `tvshows/`. Each season folder
  (for example, `Season 01`) becomes its own assignable item. Seasons share
  artwork from the show root, named `poster.jpg`, `poster.png`, `cover.jpg`,
  or `cover.png`, in that preference order. Legacy show folders with episodes
  directly inside remain available as a single item.

The exact folder and artwork conventions are defined in
[SD Card Data Contract v1](SD-CARD-DATA-CONTRACT-v1.md).

## Direct Play and Choose & Play

Each Home category supports a parent-configurable mode:

- Games
- Movies
- Music Playlists
- TV Seasons

- Direct Play launches the legacy featured assignment immediately. Choose &
  Play opens the ordered, parent-approved collection and launches the selected
  item. Parents can change a category's mode, add or remove approved items,
  and move them in order in the native Parent Center.
- Each collection page displays four items. Selection uses an absolute item
  index, so paging does not alter stored order or resume identity.

Assignments and approvals change only stored references. They do not move or
delete media or artwork on the SD card.

## Configuration persistence

The original featured assignments remain in:

`/storage/.config/kiddos/slots.conf`

The file retains the existing `KIDDOS_SLOTS_V1` format and the four ordered,
quoted relative-path references per category. Existing featured selections
remain the Direct Play source and are migrated into the approved collection
when the new configuration is first created.

Modes and ordered collection approvals are stored separately in:

`/storage/.config/kiddos/experience.conf`

Both files store only relative-path references to `/storage/roms`; neither is
a second copy of the media catalog. Writes are atomic. An invalid existing
experience file is not replaced by an automatic migration.

Per-game progress preferences and validation metadata live beneath
`/storage/.config/kiddos/game-progress/`, keyed by the ROM's stable relative
path. RetroArch automatic states remain in RetroArch's configured savestate
directory. Factory defaults place that directory at
`/storage/.config/kiddos/game-progress/states`; sorted states use RetroArch's
core-name subdirectory and the ROM stem. Resume is the default. Fresh Start disables automatic state loading
and saving without changing native in-game saves. KiddOS resolves RetroArch's
configured savestate directory, sorted core folder, and ROM stem so launch,
validation, and reset target the same automatic `.state.auto` file. Reset
Resume Point requires explicit confirmation in the PIN-protected Parent Center
and removes only that game's automatic checkpoint, validation metadata, and a
legacy KiddOS automatic hash-path file. It reports separately when no automatic
checkpoint exists or a filesystem operation fails. Other RetroArch states,
including manual states, and native SRAM, battery, memory-card, and equivalent
saves are retained. Kid Mode disables state hotkeys and enables RetroArch's
SRAM overwrite guard while automatic states are in use. State metadata
fingerprints the ROM, core binary, and automatic-state contents. A checkpoint
with a mismatched manifest is left untouched and ignored until reset. A legacy
checkpoint without a manifest may be loaded for Resume but is not automatically
overwritten; reset it before managed autosaving resumes.

Do not delete, reset, compact, or manually rewrite this file as part of
routine development or deployment. Back it up before any explicitly approved
migration or destructive operation.

If an assigned or approved item is missing, no longer eligible, or no longer
resolves inside the ROM root, it is omitted from the child experience. The
underlying files are not modified.

## Offline architecture

The native C++ application performs filesystem discovery, artwork
eligibility checks, slot assignment persistence, and content launch/playback.
The Parent Center does not require Wi-Fi, HTTP, Python, or a browser-based
management server.

Wi-Fi functionality remains a separate service and still uses the
`wifi_helper.py` helper.

## Current scope and limitations

- The legacy four-slot file is retained for compatibility; each category has
  independent Direct Play or Choose & Play behavior.
- Native game discovery supports the seven Phase 3 platform groups with
  adjacent artwork and runtime core availability checks.
- Per-game Resume/Fresh Start settings and targeted state reset are implemented;
  actual save/resume compatibility still needs validation on each supported
  core and is not claimed as physically accepted.
- Handheld cheat selection is exact-hash matched and is Easy Mode off by
  default. On Blue's 50-game library, Kirby's Dream Land (GB) and Game & Watch
  Gallery 3 (GBC) match installed data and expose 5 and 1 Recommended choices
  through the target-tested Parent Center controller path. Their automatic
  launch files and auto-apply flags were generated in an isolated target probe.
  Master Easy Mode is currently Off and neither title has a saved cheat
  selection, so no cheat is presently active. Bubble Bobble is also an exact
  match but its `.cht` is missing from Blue due an older deployment list
  omission; that list is corrected in source, but the current immutable runtime
  update policy does not authorize `.cht` data updates. Physical cheat effects
  for the current test-card library remain pending owner retest. See the
  [Game Assistance audit](overnight/2026-12-10-game-assistance-audit.md).
- Movies, playlists, and TV shows require their category-specific artwork and
  media content.
- Music playlists and TV seasons are assignable containers; tracks and
  individual episodes are not Parent Center items.
- Artwork replaced in place may not be detected until the application
  reloads its library data.
- Multiplayer workflows, including Pokémon trading and head-to-head play,
  remain future work.
