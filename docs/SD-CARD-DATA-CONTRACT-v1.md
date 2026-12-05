# Retro KiddOS SD Card Data Contract v1

**Status:** Native, offline Parent Center contract; extended for Phase 3
**Original contract baseline:** `832790a1c8c5644e8b8bddc241f6536e32fb895e`

This document defines how KiddOS discovers parent-prepared content on the SD card. The SD card is the source of truth for media files, artwork, and folder organization. KiddOS must not copy media into an internal catalog or require a network service to browse or assign it.

## 1. General rules

- Content is discovered beneath the device ROM root (currently `/storage/roms`).
- Hidden files and folders (names beginning with `.`) are ignored.
- File-extension matching is case-insensitive.
- A discovered item must resolve to a regular file or directory inside the ROM root. Paths that resolve outside that root are rejected.
- Only items meeting the category's artwork and content requirements appear in the Parent Center's assignable library.
- Parent Center manages assignments, not files. Assigning, replacing, or unassigning an item must never delete or move SD-card content.
- Each Home category independently uses Direct Play or Choose & Play. Direct Play has one featured item; Choose & Play has an ordered parent-approved collection.
- Music playlists are assignable containers. TV seasons, not whole shows, are independently assignable. Tracks and individual episodes are not Home assignments.

## 2. Folder and artwork conventions

### Games

Games remain in their existing platform-specific folders directly under the ROM root. The folder and extension conventions currently defined by the catalog are:

| Platform folder | Accepted game extensions |
|---|---|
| `gb/` | `.gb`, `.zip` |
| `gbc/` | `.gbc`, `.zip` |
| `gba/` | `.gba`, `.zip` |
| `arcade/` | `.zip`, `.7z` |
| `snes/` | `.sfc`, `.smc`, `.zip` |
| `genesis/` or `megadrive/` | `.gen`, `.md`, `.bin`, `.smd`, `.zip` |
| `nes/` | `.nes`, `.zip` |
| `ngp/` | `.ngp`, `.zip` |
| `ngpc/` | `.ngc`, `.zip` |

Artwork is placed alongside the game file and has the same filename stem. Supported artwork extensions are `.png`, `.jpg`, and `.webp`; matching is case-insensitive. If more than one matching image exists, preference is PNG, then JPG, then WebP, with filename order used to break ties.

The release supports seven platform groups: Game Boy/Game Boy Color, Game Boy Advance, NES, SNES, Genesis/Mega Drive, Neo Geo Pocket/Color, and Arcade. The paired folders share one group and core where appropriate. Master System and other platforms are out of scope. The folder is authoritative for ambiguous extensions such as `.zip` and `.bin`; do not infer a system from the extension alone.

Preferred core candidates are:

| Platform group | RetroArch core candidate |
|---|---|
| Game Boy / Game Boy Color | Gambatte (`gambatte_libretro.so`) |
| Game Boy Advance | mGBA (`mgba_libretro.so`) |
| NES | FCEUmm (`fceumm_libretro.so`) |
| SNES | Snes9x (`snes9x_libretro.so`) |
| Genesis / Mega Drive | Genesis Plus GX (`genesis_plus_gx_libretro.so`) |
| Neo Geo Pocket / Color | Beetle NeoPop (`beetle_ngp_libretro.so`) |
| Arcade | FinalBurn Neo (`fbneo_libretro.so`) |

These are preferred candidate filenames. Blue's firmware contains readable AArch64 builds of all seven preferred cores in `/usr/lib/libretro`; Gambatte is also present in `/storage/cores`. The device catalog checks both locations, and the launcher checks again immediately before launch. Core presence is verified; representative gameplay performance and compatibility remain pending physical evaluation.

The controller uses the installed GO-Super Gamepad RetroPad mapping, with each core's standard system button layout. The Kid Mode overlay disables RetroArch menu shortcuts and routes audio through the KiddOS guard. Profiles request full-screen 720×720 output with a square viewport and no overscan crop. Physical mapping, stretch, and performance checks remain pending for each newly enabled core.

Arcade ZIP/7z files must be valid FinalBurn Neo sets, with matching set names, ROM contents/revisions, and any required BIOS data. Discovery and artwork do not prove arcade compatibility. FBNeo is strict about set matching; unsupported or mismatched sets safely fail to launch. Do not provide or download copyrighted ROMs.

Example:

```text
/storage/roms/
  gb/
    Tetris.gb
    Tetris.png
```

### Movies

- Directory: `movies/`
- Movies are individual files directly inside this directory; discovery is not recursive.
- Accepted extensions: `.mp4`, `.mkv`, `.avi`, `.mov`, `.m4v`.
- Each movie requires an adjacent image with the same filename stem.
- Accepted artwork extensions: `.png` and `.jpg`, case-insensitive.
- If both are present, PNG is preferred over JPG.

Example:

```text
/storage/roms/
  movies/
    The Movie.mp4
    The Movie.png
```

### Music playlists

- Directory: `music/`
- Each immediate child directory is one playlist.
- A playlist requires `cover.jpg` or `cover.png`; JPG is preferred when both exist.
- The playlist must contain at least one supported audio file. Tracks may be in the playlist directory or in nested subdirectories.
- Accepted audio extensions: `.mp3`, `.m4a`, `.aac`, `.flac`, `.ogg`, `.opus`, `.wav`, `.wma`.
- The playlist folder is the assignable item. Individual tracks are not shown as Parent Center items.
- Optional individual track art is associated by an adjacent sidecar named by appending `.cover.jpg` or `.cover.png` to the full audio filename. For example, `track-01.mp3.cover.jpg`. JPEG and PNG are supported. MP3 ID3v2 APIC and FLAC PICTURE artwork is extracted when practical; explicit sidecars take priority, then embedded art, then playlist cover art.
- The sidecar name is the stable local contract for future Media Manager ingestion, preview, replacement, and offline playback. No network artwork lookup is performed by the handheld.
- Shuffle/repeat settings are stored per playlist beneath `/storage/.config/kiddos/music-state/`. A legacy global choice in `experience.conf` seeds a playlist only until that playlist receives its own saved player options.

Example:

```text
/storage/roms/
  music/
    Favorite Songs/
      cover.jpg
      track-01.mp3
      track-01.mp3.cover.jpg
      track-02.mp3
```

### TV Shows

- Directory: `tvshows/`
- Each immediate child directory is one show.
- The show folder provides shared artwork and is the discovery root; it is not itself the assignable Home item.
- Each season subfolder is a separate assignable Parent Center item. A season is eligible when it contains at least one supported episode file.
- Shared show artwork is resolved from the show root using this preference order: `poster.jpg`, `poster.png`, `cover.jpg`, `cover.png`.
- A season's display name should combine the show title and season number, such as “TMNT Season 1”.
- Accepted episode extensions: `.mp4`, `.mkv`, `.avi`, `.mov`, `.m4v`, `.webm`.
- Each show's episodes are stored in season subfolders.
- Season folders use zero-padded numeric names: `Season 01`, `Season 02`, etc.
- The SD-card organizer standardizes season folders and episode filenames during import. It renames only the SD-card copies; original source files must not be renamed or modified.
- Episode filenames use this format: `SHOW NAME - S##E## - EPISODE NAME.ext`.

  Example: `Pokemon - S01E01 - Pokemon I Choose You.mp4`

- Season and episode numbers are zero-padded so ordinary alphabetical sorting produces the correct playback order.
- The organizer should identify season and episode numbers where possible and standardize filenames automatically. If it cannot confidently determine an episode's season or number, it must flag the file for the parent to resolve rather than guessing.
- Before copying, the organizer should show the parent the resulting episode order.
- The device plays episodes sequentially in season and episode order, resumes from the saved position, and exits the show after the final episode. TV shows do not loop.

Example:

```text
/storage/roms/
  tvshows/
    Pokemon/
      poster.jpg
      Season 01/
        Pokemon - S01E01 - Pokemon I Choose You.mp4
        Pokemon - S01E02 - Pokemon Emergency.mp4
      Season 02/
        Pokemon - S02E01 - Example Episode.mp4
```

## 3. Parent Center assignment behavior

Each Home category has its own mode:

- **Direct Play:** one featured game, movie, playlist, or TV season launches immediately from Home.
- **Choose & Play:** Home opens the ordered collection of approved items. Parents add, remove, and order entries in Parent Center. The child sees no file browser, search, sorting, or platform filters.

The parent can clear the Direct Play assignment or a Choose & Play collection. An item cannot be duplicated within one category's approved collection. TV assignments refer to a season directory; its artwork is resolved from the show folder. A season contains only that season's ordered episodes.

Items without required artwork or playable content are not eligible. A playlist must contain at least one supported audio track. A TV season must contain at least one supported episode file.

## 4. Assignment persistence and item references

Legacy featured assignments remain in `/storage/.config/kiddos/slots.conf` using the `KIDDOS_SLOTS_V1` format. Direct Play reads the first slot for each category. Existing selections remain available after migration.

Per-category modes and ordered approvals are stored in `/storage/.config/kiddos/experience.conf`. `KIDDOS_EXPERIENCE_V1` stores modes and approved item references; `KIDDOS_EXPERIENCE_V2` adds music shuffle and repeat options. If no experience file exists, KiddOS migrates the existing featured selections and defaults all categories to Direct Play. A malformed existing experience file is not silently replaced.

Both assignment files store paths relative to the ROM root, not absolute mount paths. The reader validates references against the current catalog and ROM root before use. Missing or ineligible items are omitted; underlying files remain unchanged. Catalog inventory, media metadata, artwork, and media files are not copied into configuration.

## 5. Game progress data

Per-game Resume/Fresh Start preferences, automatic RetroArch states, and state-validation metadata are stored beneath `/storage/.config/kiddos/game-progress/`. Stable game identity is derived from the ROM's relative path. A state manifest records ROM and core fingerprints and the automatic-state checksum. A state without a matching manifest is preserved and not loaded or overwritten until the parent resets that game's progress.

Reset Resume Point requires explicit confirmation and removes only the selected game's automatic `.auto` resume state and validation metadata. It preserves other RetroArch state files and all native SRAM, battery, memory-card, and equivalent in-game saves. The progress directory is runtime state, not a media catalog or assignment source.

## 6. Game assistance data

The read-only, versioned cheat source data ships beneath `/storage/roms/.kiddos/cheat-data/`. It contains six libretro `.cht` files matched to installed raw GB/GBC ROM revisions using No-Intro MD5 metadata; attribution and the CC BY-SA 4.0 license are stored beside the data. No ROM bytes are included.

The global Easy Mode setting is stored in `/storage/.config/kiddos/game-assistance/easy-mode.conf` and defaults Off. Per-game selected cheat IDs are stored under `games/`, keyed by a stable ROM-root-relative identity. Disabling Easy Mode does not clear those selections. On launch, KiddOS builds a core/game-specific RetroArch cheat file beneath `autoload/` and enables auto-apply only for a matching supported ROM when Easy Mode is on and at least one cheat is selected. Unmatched ROM revisions and unsupported cores receive an isolated empty cheat path. A duplicate-key precedence defect in RetroArch 1.20.0's generated runtime profile was corrected; the game effect after the correction awaits Blue owner evaluation. These files do not alter native game saves or progress-state configuration.

## 7. Offline and implementation boundary

The native C++ application is responsible for filesystem discovery, artwork eligibility, slot assignment persistence, and passing selected content to the existing launch/playback paths.

The finished Parent Center must work without Wi-Fi, HTTP, a Python process, the management server, or Remote Management. Existing Python catalog/server code may remain temporarily during replacement and verification, but it is not part of the target architecture and must not receive new features.

## 8. Compatibility note

This contract formalizes the folder and artwork conventions found in the existing catalog at the baseline commit above. Where current native scanners disagree with these rules (notably movie artwork filtering and playlist-level music discovery), the contract is authoritative for the native replacement.
