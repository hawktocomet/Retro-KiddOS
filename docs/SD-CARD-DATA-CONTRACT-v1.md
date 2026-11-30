# Retro KiddOS SD Card Data Contract v1

**Status:** Initial contract for the native, offline Parent Center
**Baseline reviewed:** `832790a1c8c5644e8b8bddc241f6536e32fb895e`

This document defines how KiddOS discovers parent-prepared content on the SD card. The SD card is the source of truth for media files, artwork, and folder organization. KiddOS must not copy media into an internal catalog or require a network service to browse or assign it.

## 1. General rules

- Content is discovered beneath the device ROM root (currently `/storage/roms`).
- Hidden files and folders (names beginning with `.`) are ignored.
- File-extension matching is case-insensitive.
- A discovered item must resolve to a regular file or directory inside the ROM root. Paths that resolve outside that root are rejected.
- Only items meeting the category's artwork and content requirements appear in the Parent Center's assignable library.
- Parent Center manages assignments, not files. Assigning, replacing, or unassigning an item must never delete or move SD-card content.
- The current Home experience has one featured assignment per category: one game, one movie, one music playlist, and one TV season.
- Parent Center manages assignments, not files. Each category has one featured assignment; replacing or clearing it changes only the reference and never deletes or moves SD-card content.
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
| `mastersystem/` | `.sms`, `.zip` |
| `nes/` | `.nes`, `.zip` |

Artwork is placed alongside the game file and has the same filename stem. Supported artwork extensions are `.png`, `.jpg`, and `.webp`; matching is case-insensitive. If more than one matching image exists, preference is PNG, then JPG, then WebP, with filename order used to break ties.

The existing catalog defines all eight platform families above, but its current initial-release enabled-system setting and slot-eligibility checks are narrower. Native implementation must preserve actual launcher support and must not make an unsupported game assignable merely because it was discovered.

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

Example:

```text
/storage/roms/
  music/
    Favorite Songs/
      cover.jpg
      track-01.mp3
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

Parent Center manages one featured Home assignment in each category:

- Games: one game.
- Movies: one movie.
- Music Playlists: one playlist.
- TV: one season from a show.

A parent can assign or replace the featured item, or clear the assignment. Assignment changes only the stored reference; it never deletes or moves the media. The same item must not appear as a duplicate choice when it is already assigned. For TV, the parent selects a season, while the artwork is resolved from the parent show folder.

Items without required artwork or playable content are not eligible. A playlist must contain at least one supported audio track. A TV season must contain at least one supported episode file.

## 4. Slot persistence and item references

The native implementation stores only the four featured assignments (one per category) in a small local configuration. It does not persist a second copy of the discovered catalog, media metadata, artwork, or media files.

Assignments refer to content by its path relative to the ROM root, not by an absolute mount path. The native reader resolves and validates that relative path against the current ROM root before use. If an assigned item is missing, no longer eligible, or no longer resolves inside the ROM root, its featured assignment is treated as unavailable; the underlying files are never modified.

The precise on-disk configuration filename and serialization are implementation details of the native slot manager and must be versioned. They must not become a second source of truth for content inventory.

## 5. Offline and implementation boundary

The native C++ application is responsible for filesystem discovery, artwork eligibility, slot assignment persistence, and passing selected content to the existing launch/playback paths.

The finished Parent Center must work without Wi-Fi, HTTP, a Python process, the management server, or Remote Management. Existing Python catalog/server code may remain temporarily during replacement and verification, but it is not part of the target architecture and must not receive new features.

## 6. Compatibility note

This contract formalizes the folder and artwork conventions found in the existing catalog at the baseline commit above. Where current native scanners disagree with these rules (notably movie artwork filtering and playlist-level music discovery), the contract is authoritative for the native replacement.
