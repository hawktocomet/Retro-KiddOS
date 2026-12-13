# Retro KiddOS SD Card Data Contract v1

**Status:** Native, offline Parent Center contract; Phase 4.25 content settings
**Original contract baseline:** `832790a1c8c5644e8b8bddc241f6536e32fb895e`

This document defines how KiddOS discovers parent-prepared content on the SD card. The SD card is the source of truth for media files, artwork, and folder organization. KiddOS must not copy media into an internal catalog or require a network service to browse or assign it.

## 1. General rules

- Content is discovered beneath the device ROM root (currently `/storage/roms`).
- Hidden files and folders (names beginning with `.`) are ignored.
- File-extension matching is case-insensitive.
- A discovered item must resolve to a regular file or directory inside the ROM root. Paths that resolve outside that root are rejected.
- Only items meeting the category's artwork and content requirements appear in the Parent Center's assignable library.
- Parent Center manages assignments, not files. Assigning, replacing, or unassigning an item must never delete or move SD-card content.
- Each Home category independently uses Direct Play or Choose & Play. Direct Play has one parent-selected installed item; Choose & Play has every valid installed item in parent-controlled order. Valid installed content has no handheld approval state.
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
- Playlists default to Music mode. An optional `playlist.conf` in the playlist root can set `playback_mode=story`; absent or unknown values remain Music. This is a playlist playback setting and does not add a new content category or change slot assignments.
- Story playlists play chapters in the existing filename order, sequentially, without shuffle or repeat. Use zero-padded chapter names when ordering matters.
- Optional individual track art is associated by an adjacent sidecar named by appending `.cover.jpg` or `.cover.png` to the full audio filename. For example, `track-01.mp3.cover.jpg`. JPEG and PNG are supported. MP3 ID3v2 APIC and FLAC PICTURE artwork is extracted when practical; explicit sidecars take priority, then embedded art, then playlist cover art.
- The sidecar name is the stable local contract for future Media Manager ingestion, preview, replacement, and offline playback. No network artwork lookup is performed by the handheld.
- Music mode retains its existing listening-session checkpoint and per-playlist shuffle preference beneath `/storage/.config/kiddos/music-state/`. Music playlists loop; repeat is not configurable or persisted.
- Story mode stores independent playback progress for each playlist beneath `/storage/.config/kiddos/music-state/`. It checkpoints while playing and immediately on pause, stop, graceful shutdown, or chapter change. Resuming rewinds ten seconds once, clamped at the beginning. A changed or missing audio file discards its old progress.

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

Story playlists use the same folder, artwork, slot, and direct/choose behavior.
For a single-file audiobook, add `playlist.conf` beside the audio file:

```text
/storage/roms/
  music/
    Bedtime Story/
      cover.jpg
      playlist.conf        # playback_mode=story
      Bedtime Story.mp3
```

`playlist.conf` contains one line:

```text
playback_mode=story
```

For a multi-chapter audiobook, keep chapters in that playlist folder and use
zero-padded names so alphabetical order is playback order:

```text
/storage/roms/
  music/
    The Hobbit/
      cover.jpg
      playlist.conf        # playback_mode=story
      Chapter 01 - An Unexpected Party.mp3
      Chapter 02 - Roast Mutton.mp3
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
- **Choose & Play:** Home opens every valid installed item in the ordered collection. Parents arrange order in Parent Center. Content is curated on the computer and installed on the handheld; no approval, hiding, filtering, or bulk content controls exist on the handheld.

The parent selects any valid installed item for Direct Play. The other items remain installed but are not shown by that category's Direct Play tile. Switching modes preserves both the Direct Play assignment and Choose & Play order. New valid installs append to an existing order. TV assignments refer to a season directory; its artwork is resolved from the show folder. A season contains only that season's ordered episodes.

Items without required artwork or playable content are not eligible. A playlist must contain at least one supported audio track. A TV season must contain at least one supported episode file.

## 4. Assignment persistence and item references

Legacy featured assignments remain in `/storage/.config/kiddos/slots.conf` using the `KIDDOS_SLOTS_V1` format. Direct Play reads the first slot for each category. Existing selections remain available after migration.

Per-category modes and collection order are stored in `/storage/.config/kiddos/experience.conf`. Direct Play references remain in `slots.conf`.

- `KIDDOS_EXPERIENCE_V1` stores category modes and ordered collection references.
- `KIDDOS_EXPERIENCE_V2` adds music shuffle and repeat options.
- `KIDDOS_EXPERIENCE_V3` adds the retired approved/hidden set and alphabetical/manual order mode. V3 remains a supported migration input only.
- `KIDDOS_EXPERIENCE_V4` is a supported migration input. Its final line stores legacy music shuffle and repeat flags; migration retains shuffle and discards repeat.
- `KIDDOS_EXPERIENCE_V5` is the active format. In fixed category order (Games, Movies, Music, TV Shows), each record stores `D` or `C`, an item count, and that many quoted ROM-root-relative references in collection order. The final line stores only the music shuffle flag. V5 contains no approval state, order-mode field, or repeat state.

### Music player state

Music mode keeps its existing
`/storage/.config/kiddos/music-state/<stable-playlist-id>.conf` file:
`KIDDOS_MUSIC_STATE_V1`, one quoted absolute track path, and a position in
seconds. Its ID is the 64-bit FNV-1a hash of the canonical playlist directory
path. This remains a single last-listening-session checkpoint. Existing V1
files need no migration. Shuffle preference remains in a separate `.options`
file; the current V2 format contains only shuffle. Legacy V1 options retain
shuffle and discard repeat when upgraded.

Story mode uses the same stable playlist ID with a `.story` suffix and the
`KIDDOS_STORY_PROGRESS_V1` format. The atomic file contains the playlist and
track paths, position, file device/inode/size/modified/changed timestamps, and
a pending-rewind marker. A fingerprint mismatch clears that playlist's saved
progress and playback starts from the beginning of available content. A
pending marker makes an interrupted resume idempotent. Existing Music V1
checkpoints are not imported into Story mode because they do not contain a
content fingerprint. The future Media Manager must preserve both `.conf` and
`.story` files and must not reinterpret either as a per-track catalog.

On V1/V2/V3/V4 migration, KiddOS writes a retained `experience.conf.pre-v5` copy before replacing the old file. Existing ordered collection entries are retained where valid; V3 alphabetical mode preserves the previously displayed order. All remaining valid installed items are appended deterministically. V3 items previously hidden from children become available in Choose & Play. Direct Play assignments remain in `slots.conf` and are never selected or rewritten as a fallback when missing. For a new configuration without prior order, installed content starts alphabetically. On startup, removed items are pruned from collection order and newly installed items append; underlying media is never deleted. A malformed file or failed backup/write is not silently replaced or reported as success. V5 is saved through a temporary file and rename.

Both configuration files store paths relative to the ROM root, not absolute mount paths. The reader validates references against the current catalog and ROM root before use. Missing or ineligible items are omitted from presentation; Direct Play never falls back to an unrelated item. Catalog inventory, media metadata, artwork, and media files are not copied into configuration.

## 5. Game progress data

Per-game Resume/Fresh Start preferences, automatic RetroArch states, and state-validation metadata are stored beneath `/storage/.config/kiddos/game-progress/`. The factory RetroArch `savestate_directory` is `/storage/.config/kiddos/game-progress/states`; when sorted savestates are enabled, RetroArch stores the automatic state in its core-name subdirectory using the ROM stem. Stable game identity is derived from the ROM's relative path. A state manifest records ROM and core fingerprints and the automatic-state checksum. A state without a matching manifest is preserved and not loaded or overwritten until the parent resets that game's progress. Native SRAM, battery, memory-card and equivalent game saves remain routed through each core's normal save-file configuration.

Reset Resume Point requires explicit confirmation and removes only the selected game's automatic `.auto` resume state and validation metadata. It preserves other RetroArch state files and all native SRAM, battery, memory-card, and equivalent in-game saves. The progress directory is runtime state, not a media catalog or assignment source.

## 6. Game assistance data

The read-only cheat source data ships beneath `/storage/roms/.kiddos/cheat-data/`. The generated offline package is `catalogs/<catalog-sha256>/` and contains a compact metadata catalog, deduplicated CHT data blob, checksums, attribution and upstream CC BY-SA 4.0 license. It is generated reproducibly from a pinned `libretro/libretro-database` commit and the No-Intro DAT files at that same revision. No ROM bytes are included. Runtime matching requires the canonical platform folder, supported raw-ROM extension, exact byte size and SHA-1, then validates the core mapping and selected CHT block hash. The executable pins the catalog digest. Placeholder-only upstream records, ambiguous revisions, title-only matches and FBNeo archive records are not exposed. Keep the catalog, attribution and license together when manually preparing GAMES or integrating a future Media Manager. The existing loose GB/GBC CHT files remain for earlier binaries. Deploy a catalog and its matching executable together; do not install arbitrary or partial runtime files.

Master Easy Mode is stored in `/storage/.config/kiddos/game-assistance/easy-mode.conf` and defaults Off. Per-game assistance is stored independently as `games/<identity>.enabled` using the `KIDDOS_GAME_ASSISTANCE_ENABLED_V1` format; it defaults On for compatibility with existing per-game cheat selections. Per-game selected cheat IDs remain in `games/<identity>.conf`. Both files use a stable ROM-root-relative identity and atomic writes. Changing one of these three controls does not clear or change either of the others. A selected cheat is enabled for launch only when Master Easy Mode, that game's assistance switch, and that individual cheat are all On. Otherwise the generated core/game-specific RetroArch cheat file keeps the code disabled and auto-apply off. Unmatched ROM revisions and unsupported cores receive an isolated empty cheat path. These files do not alter native game saves or progress-state configuration.

## 7. Device configuration contracts

Settings live under `/storage/.config/kiddos/`, are independent of content
files, and must be preserved when a Media Manager provisions another setting.
The application writes settings atomically where practical.

### Sound and display

- `audio.conf` remains the shared audio settings source, including current
  logical volume, mute, and maximum: `version=1`, `volume=<0..100>`,
  `maximum=<0..100>`, and `muted=<true|false>`. The existing missing-file
  defaults remain maximum 40%, current volume 25%, and unmuted. Maximum volume
  is enforced by the hardware service for the shared speaker/headphone control
  path. It is a software percentage, not a guaranteed sound pressure limit.
- `brightness-limit.conf` contains `version=1` and `maximum=<N>`, where `N`
  is 10 through 100 in ten-point steps. If absent, the maximum is 100%.
  Hardware service applies the cap on startup, physical rocker changes, and
  settings reload. Increasing the cap does not raise current brightness.

### Wi-Fi

`wifi-enabled.conf` contains exactly one line: `wifi-enabled=0` or
`wifi-enabled=1`. Release-image provisioning writes `wifi-enabled=0` for a
cleanly provisioned device. If the file is absent, startup leaves ConnMan's
current radio state untouched; this preserves existing development-device
connectivity. The release policy runs after ConnMan and storage initialization;
the existing early-start hook applies the preference when used by an existing
installation. Wireless health recovery recognizes `wifi-enabled=0` as an
intentional offline state after its driver/service checks. Disabling Wi-Fi
retains saved ConnMan credentials. Forgetting a network removes only the
explicitly selected saved ConnMan service.

### Appearance and game visual styles

`theme.conf` contains `version=1` and one `theme=<name>` line. Valid names are
`Blue`, `Purple`, `Green`, `Pink`, `Red`, `Orange`, `Teal`, and `Graphite`;
an absent file selects the canonical Blue palette.

`game-visual-styles.conf` uses header `KIDDOS_GAME_VISUAL_STYLES_V1`, followed
by one `system "<group>" "original"` line for each of `gb`, `gbc`, `gba`,
`nes`, `snes`, `genesis`, `ngp`, `ngpc`, and `arcade`, and optional
`game "<relative ROM path>" "default|original"` lines. An absent override
means Use System Default. At this release boundary every per-system default
is Original; unsupported or unvalidated effects are rejected.

### PIN and offline recovery

The PIN hash is stored at `/storage/.config/kiddos/pin.hash`. It is one
OpenSSL SHA-512 crypt line beginning `$6$`, containing a random salt and hash,
with mode `0600`; the KiddOS configuration directory mode is `0700`. Plaintext
PINs are never written. First initialization creates the default PIN `1234`
only when the hash file is absent; a malformed existing hash fails closed.

Phase 5 desktop recovery is an offline, physical-SD-card operation. With the
volume mounted on the desktop, the Media Manager may remove only
`/storage/.config/kiddos/pin.hash` (the same path relative to the mounted
Storage partition). On next initialization KiddOS creates the default PIN,
which the parent can then change through authenticated Parent Center. Recovery
must preserve all other settings, saved Wi-Fi credentials, content and
artwork, device identity, game assistance, native saves, and automatic resume
checkpoints. Do not delete the `kiddos` configuration tree or offer a broad
reset. The desktop utility is not part of Phase 4.

Device identity and unique device naming are Phase 5 provisioning concerns.
The future Media Manager may provision `theme.conf` by writing a valid
configuration atomically; absent configuration must continue to mean Blue.

### Per-device settings and playback checkpoints

These settings are stored on the STORAGE partition under
`/storage/.config/kiddos/` and must be initialized or retained independently
for each handheld:

- `game-display-profiles.conf` — per-platform Fit/Stretch and bezel settings.
- `media-display-profiles.conf` — independent Movie and TV Fit/Stretch settings.
- `game-visual-styles.conf` — per-platform screen-effect and palette settings.
- `theme.conf`, `audio.conf`, `brightness-limit.conf`, `wifi-enabled.conf`,
  `slots.conf`, `experience.conf`, and `pin.hash` — device preferences and
  Parent Center configuration.
- `game-progress/`, `music-state/`, `movie-watch-later/`,
  `tv-watch-later/` — game save/resume and playback progress.

Do not copy these paths from Blue to Purple as a bulk configuration seed.
Establish a separate backup and retain each device's own settings, saved
progress, credentials, and identity. The Parent PIN hash is device-specific;
never write a plaintext PIN into a content preparation package.

### Desktop Media Manager content and device provisioning contract

The Media Manager owns the complete computer-side master library and decides
which valid media files and artwork are installed on a handheld. Installation
copies content into the documented category folders and preserves supported
format, core, artwork, and path-containment requirements. Every valid installed
item is available in Choose & Play; the handheld has no approval list to
synchronize. Media Manager updates must preserve `slots.conf`, category modes
and order, game settings/progress, restrictions, Wi-Fi preferences, theme, PIN,
device identity, and rollback files. Removing an item from the installed set
may make it unavailable to the handheld, but must not delete a computer-side
master or rewrite an unrelated setting.

Phase 5 provisioning format proposals (reserved; Phase 4 does not read these
files):

- `/storage/.config/kiddos/device-id.conf`: header `KIDDOS_DEVICE_ID_V1`, then
  one lowercase canonical UUID (36 ASCII characters). Generate once during
  provisioning; ordinary library sync and device rename preserve it.
- `/storage/.config/kiddos/device-name.conf`: header
  `KIDDOS_DEVICE_NAME_V1`, then one quoted UTF-8 name. Accept 1–32 printable
  Unicode characters with no control characters or line breaks. Rename writes
  this file atomically and does not change the unique device ID. Until the
  runtime reads this contract, Device Information uses the actual system
  hostname and reports unavailable if it cannot be read.
- Both files use mode `0600`, a same-directory temporary file, flush, and
  atomic rename. Invalid existing identity data must be reported for repair;
  never silently generate a replacement identity during an ordinary sync.
- PIN recovery removes only `pin.hash` from the mounted Storage partition.
  The next KiddOS initialization creates the default PIN. The Media Manager
  must leave content, identity, modes, ordering, restrictions, Wi-Fi, saves,
  and progress untouched.

## 8. Offline and implementation boundary

The native C++ application is responsible for filesystem discovery, artwork eligibility, slot assignment persistence, and passing selected content to the existing launch/playback paths.

The finished Parent Center must work without Wi-Fi, HTTP, a Python process, the management server, or Remote Management. Existing Python catalog/server code may remain temporarily during replacement and verification, but it is not part of the target architecture and must not receive new features.

## 9. Compatibility note

This contract formalizes the folder and artwork conventions found in the existing catalog at the baseline commit above. Where current native scanners disagree with these rules (notably movie artwork filtering and playlist-level music discovery), the contract is authoritative for the native replacement.
