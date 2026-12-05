# Retro KiddOS frontend architecture

This describes the Phase 3 native SDL/C++ frontend in `device/working-ui` and
its responsibilities on the Christmas release branch. It is the application
architecture, not a claim that all firmware services have been separated from
the stock device platform.

## Application flow

`main.cpp` starts `Application`. The application initializes PIN and catalog
state, creates SDL/UI resources, dispatches controller and hardware-service
events, coordinates screen transitions, and tears down SDL before handing a
game or media item to its existing playback service. Games run through
RetroArch; movies, TV, and music retain their existing MPV/ALSA paths.

The application returns to KiddOS Home after a game, movie, or TV launch ends.
Music runs only in Now Playing and is stopped when Home is reached. The
hardware service continues to own volume, mute, brightness, and the Home hold.

## Main source responsibilities

| Component | Responsibility |
|---|---|
| `app/Application.cpp` | SDL lifecycle, input dispatch, controller coordination, hardware event handling, catalog refresh, player handoff, Home return |
| `app/NavigationController.cpp` | Semantic screen input, category paging, Parent Center and playback navigation |
| `app/ParentCenter.cpp` | Category modes, approved-item order, music options, per-game progress and assistance controls, parent library and persistence orchestration |
| `input/Input.hpp` | Physical joystick-button IDs to semantic actions; X's progress action is handled only in Parent Library |
| `navigation/CollectionGrid.hpp` | Four-item collection pages, edge paging, clamping and incomplete-page behavior |
| `services/LibraryData.cpp` | Safe SD catalog discovery, artwork eligibility, slot/experience configuration, legacy migration, TV season enumeration |
| `services/GamePlatform.hpp` | Seven supported platform groups, folder-authoritative extensions, preferred core candidates and Kid Mode profile selection |
| `services/GameCatalog.cpp` | Loads the active Direct Play item or parent-approved game collection |
| `services/GameLauncher.cpp` | Runtime core selection, isolated RetroArch profile, controller exit handling, progress-state and ROM-matched assistance launch policy |
| `services/GameProgressStore.cpp` | Stable per-ROM Resume/Fresh Start preferences, automatic-state fingerprints and targeted reset |
| `services/GameAssistanceStore.cpp` | Exact-ROM cheat catalog resolution, parent-selected cheat persistence and isolated RetroArch game-specific cheat files |
| `services/MovieCatalog.cpp`, `services/TVShowCatalog.cpp`, `services/MusicCatalog.cpp` | Loads active media assignments/collections and preserves item identity |
| `services/MediaPlaybackWorkflow.cpp` | Movie and TV selection validation and launch coordination |
| `services/MovieLauncher.cpp`, `services/TVShowLauncher.cpp` | Existing MPV/ALSA video engine, resume, controls and season-local episode playback |
| `services/MusicWorkflow.cpp`, `services/MusicLauncher.cpp` | Track navigation, pause/seek, playlist bookmarks, MPV IPC and natural completion |
| `app/MusicPlaybackController.cpp` | Now Playing UI state, metadata, progress refresh, album art and playback controls |
| `screens/*.cpp`, `ui/UI.cpp` | SDL presentation and UI resource ownership |
| `device/hardware-service` and `device/shared` | Physical audio/brightness/Home policies and control protocol; unchanged in Phase 3 |

## Navigation and catalog contract

Home remains four category tiles: Games, Movies, Music playlists, and TV
seasons. Each category independently uses Direct Play or Choose & Play. Direct
Play resolves the legacy featured item. Choose & Play resolves an ordered
parent-approved collection and presents four items per page. Child navigation
has no file browser, search, sort, or platform filters.

`slots.conf` remains backward compatible. `experience.conf` stores category
modes and ordered relative paths; version 2 also stores music shuffle/repeat.
The first creation migrates legacy featured assignments to the experience
model without changing the original slot file. Catalog refresh watches both
files. See [SD Card Data Contract v1](SD-CARD-DATA-CONTRACT-v1.md) for exact
folders and persistence rules.

TV season directories are independent catalog items. Episodes sort naturally
within their season; the existing playback engine keeps per-season resume and
returns Home at season completion. Legacy show-root episode layouts remain
available as one item.

## Game runtime and progress

Game discovery covers exactly seven platform groups. The ROM directory is
authoritative for ambiguous extensions such as ZIP and BIN. A game must have
recognizable adjacent artwork and an installed readable core. Blue has the
seven preferred candidate cores, but each newly enabled core's gameplay,
physical mapping, stretch, and save-state behavior still needs handheld review.

The Kid Mode overlay isolates RetroArch configuration/state/cheat hotkeys and
routes audio through the existing KiddOS guard. Other supported systems reuse
the GB safety overlay until a core-specific profile is justified. A generated
per-launch config sets only the selected game's progress options; the launcher
passes a stable per-game state path and leaves native save-file routing intact.
Existing state files are reused only when ROM, core, and state fingerprints
match. Mismatched states are preserved and automatic state loading/saving is
disabled until a parent resets that game's progress. Native `.srm` saves are
not removed by Reset Progress, and the SRAM overwrite guard is enabled for the
state path.

## Music and video

Now Playing owns large playlist/album artwork, track and artist/album text,
progress/time, track count, and play state. Textures are cached and progress is
refreshed once per second. Tap-versus-hold navigation is handled by
`MusicSeekGesture`; music bookmarks are stored per playlist and resolved by
track path after catalog reorder. Parent settings default to ordered playback
with repeat-all enabled; shuffle and repeat-off are persisted independently.

The video engine and its MPV configuration were not redesigned. Movie and TV
pause, seek, resume, L/R episode controls, guarded ALSA output, and hardware
controls continue through existing paths. The music player retains existing
automatic dimming. Music-specific screen-off playback was not deployed because
power-key interception and long-press behavior have not been validated.

## Parent and child boundaries

Parent Center remains PIN-protected. X opens per-game progress settings only
from the Parent Library; child-facing screens ignore it. Reset Progress uses a
separate confirmation screen. RetroArch menus stay disabled during gameplay.
The game settings page also controls the Easy Mode master switch and opens the
per-game assistance manager. Parents filter the exact-match cheat list by
Recommended, All, or Enabled and toggle choices. The global default is Off;
turning it off retains each game's choices. During launch, the frontend writes a
game-specific RetroArch `.cht` file and uses `apply_cheats_after_load` only when
Easy Mode and at least one selection are both enabled. The standard RetroArch
menu and cheat hotkeys remain disabled in Kid Mode.

Six installed raw GB/GBC ROMs match region-labelled No-Intro entries by MD5
and have corresponding `.cht` files from the same pinned libretro-database
revision. The current arcade ZIP and any other unmatched revision receive no
cheat data. Runtime application is wired to Gambatte only. Cheat effects,
other-core support, and interactions with automatic states remain unverified
until owner evaluation; no compatibility is claimed for them. The broader
Parent Center redesign remains Phase 4 work.

## Verification boundaries

Host and ARM64 builds, catalog/navigation/music/progress tests, shared audio
policy tests, the hardware-service tests, RetroArch input/profile checks, and
incremental deployment checks are tracked in
[Phase 3 Handoff](PHASE3-HANDOFF.md). Automated results and passive Blue
health checks are not physical acceptance. The owner performs one consolidated
handheld evaluation before newly enabled cores or player behavior are called
accepted.
