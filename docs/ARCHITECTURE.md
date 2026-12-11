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
A two-second Select hold is the intentional exit from playback, including
music; it preserves the existing resume data. B remains Back during menu
navigation and is inert on the music Now Playing screen. From Track Selection,
B returns to its previous music screen without stopping playback. The hardware
service continues to own volume, mute, brightness, and Pocket Mode.

## Main source responsibilities

| Component | Responsibility |
|---|---|
| `app/Application.cpp` | SDL lifecycle, input dispatch, controller coordination, hardware event handling, catalog refresh, player handoff, Home return |
| `app/NavigationController.cpp` | Semantic screen input, category paging, Parent Center and playback navigation |
| `app/ParentCenter.cpp` | Category modes, Direct Play selection and collection ordering, per-game progress and assistance, volume/brightness limits, themes, and settings persistence |
| `input/Input.hpp` | Physical joystick-button IDs to semantic actions; Parent Center submenu entry uses A, while X/Y retain their separate music actions in Now Playing |
| `navigation/CollectionGrid.hpp` | Four-item collection pages, edge paging, clamping and incomplete-page behavior |
| `services/LibraryData.cpp` | Safe SD catalog discovery, artwork eligibility, slot/experience configuration, V1–V5 migration, TV season enumeration |
| `services/GamePlatform.hpp` | Seven supported platform groups, folder-authoritative extensions, preferred core candidates and Kid Mode profile selection |
| `services/GameCatalog.cpp` | Loads the active Direct Play item or every valid installed game in collection order |
| `services/GameLauncher.cpp` | Runtime core selection, isolated RetroArch profile, controller exit handling, progress-state and ROM-matched assistance launch policy |
| `services/GameProgressStore.cpp` | Stable per-ROM Resume/Fresh Start preferences, automatic-state fingerprints and targeted reset |
| `services/GameAssistanceStore.cpp` | Exact-ROM cheat catalog resolution, parent-selected cheat persistence and isolated RetroArch game-specific cheat files |
| `services/MovieCatalog.cpp`, `services/TVShowCatalog.cpp`, `services/MusicCatalog.cpp` | Loads active media assignments/collections and preserves item identity |
| `services/MediaPlaybackWorkflow.cpp` | Movie and TV selection validation and launch coordination |
| `services/MovieLauncher.cpp`, `services/TVShowLauncher.cpp` | Existing MPV/ALSA video engine, resume, controls and season-local episode playback |
| `services/MusicWorkflow.cpp`, `services/MusicLauncher.cpp` | Track navigation, pause, one per-playlist listening-session checkpoint/options, MPV IPC and natural completion |
| `services/MusicArtworkResolver.cpp` | Explicit sidecars, supported embedded artwork extraction, cache identity and playlist fallback |
| `app/MusicPlaybackController.cpp` | Now Playing UI state, metadata, progress refresh, artwork and playback controls |
| `services/DeviceInfoService.cpp` | Read-only device name, version, battery, filesystem capacity, and installed catalog counts |
| `services/WifiService.cpp`, `wifi_helper.py` | ConnMan network listing/connection/forget operations and Wi-Fi interface details |
| `ui/ThemePalette.hpp` | Shared eight-theme palette used across existing screens |
| `services/GameVisualStyleStore.cpp` | Validated per-system Original defaults and per-game Original/System Default overrides |
| `screens/*.cpp`, `ui/UI.cpp` | SDL presentation and UI resource ownership |
| `device/hardware-service` and `device/shared` | Physical audio, brightness limit, Home policies, and control protocol |

## Navigation and catalog contract

Home remains four category tiles: Games, Movies, Music playlists, and TV
seasons. Each category independently uses Direct Play or Choose & Play. Direct
Play resolves the legacy featured item. Choose & Play resolves every valid
installed item in collection order and presents four items per page. Child
navigation has no file browser, search, sort, or platform filters.

`slots.conf` remains backward compatible and holds Direct Play references.
`experience.conf` V5 stores, independently for each category, the Direct/Choose
mode and collection order; legacy music options still seed playlists that do
not yet have player preferences. V1–V4 migration preserves prior ordering
where possible, appends all other valid installed items deterministically, and
leaves Direct Play assignments in `slots.conf`. Existing V1–V4 files receive a
`.pre-v5` rollback copy before migration. New valid installs append to the
existing collection order. There is no handheld approval state. Catalog
refresh watches both files. See
[SD Card Data Contract v1](SD-CARD-DATA-CONTRACT-v1.md) for exact folders and
persistence rules.

Parent Center is PIN-protected and organized into Content, Device, and
Security & Information sections. A category menu presents Home Mode and either
Select Item or Arrange Collection. Artwork lists are shared by Direct Play
selection, game settings, and collection arrangement. The child-facing Home
remains a fixed four-category grid; empty categories stay in place and are
non-selectable. A picks up and drops collection items; B restores an unfinished
move. Vertical lists use Up/Down, numeric values and explicit horizontal
choices use Left/Right, A enters/confirms, and B backs out. The Games section
contains the master Easy Mode control and system-style summary; per-game
settings remain explicit and preserve Phase 3 progress and assistance behavior.

## Device policies, security, and appearance

The shared hardware service owns the volume and brightness ceilings. Audio
limits reuse the existing audio settings store and apply through the existing
hardware control path; brightness uses
`/storage/.config/kiddos/brightness-limit.conf` and a hardware-service reload
message. The service clamps rocker and persisted values to the configured
maximum while leaving automatic display dimming below the normal user minimum
available. Missing brightness policy means 100%.

During an active music-screen heartbeat lease, the hardware service claims the
dedicated `rk8xx_pwrkey` evdev node with `EVIOCGRAB`. This is scoped to the
music session; closing the descriptor releases the key to systemd-logind, and
the global `HandlePowerKey` setting is unchanged. A release shorter than 1.5
seconds toggles Music Pocket Mode. A hold of 1.5 seconds requests the device's
observed normal `suspend` action. Pocket Mode powers down the backlight through
the backlight `bl_power` interface while keeping the logical brightness
setting separate. Restoration writes the current parent-limited brightness
before unblanking. While pocketed, music timeout and brightness-limit updates
do not write the backlight brightness attribute, so they cannot undo the
power-off request. Ordinary inputs do not wake the display: the UI filters
face/D-pad/START/SELECT while retaining L/R; the hardware service continues to
handle volume and ignores the inward mute toggle. A short power press wakes and
resets the inactivity timer.
On music exit, UI socket loss, service shutdown, or session-lease expiry, the
service restores display power and releases the power-key grab. Startup also
restores the persisted brightness and unblanks the display after an unclean
service failure. The owner passed all 18 Phase 4.5 checks and the six final
pocket-lock checks on Blue with the original stock kernel and corrected Linux
DTB. This includes uninterrupted volume adjustment and pocketed mute
suppression. The complete accepted baseline is frozen in the Phase 4.5 handoff.

Wi-Fi settings stay in the Parent Center. ConnMan retains saved credentials;
disabling Wi-Fi changes the radio preference only. Release provisioning seeds
`wifi-enabled.conf` to disabled. The startup unit applies that setting after
ConnMan and storage seeding, the stock early-start hook applies it for an
existing installation path, and the wireless health check treats intentional
radio-off as a valid offline state after core checks. Missing preference files
remain no-ops, preserving development connectivity.

The shared palette starts from the existing Blue renderer colors and also
defines Purple, Green, Pink, Red, Orange, Teal, and Graphite. Theme selection
persists in `theme.conf`; artwork, layouts, and navigation are not theme
specific. Device Information reads live system and eligible-catalog data and
has no maintenance controls.

The four-digit PIN remains a SHA-512 crypt hash in
`/storage/.config/kiddos/pin.hash`. It locks on Home return and after five
idle minutes. Five incorrect attempts trigger a five-second delay. Phase 5
recovery is offline and file-specific: remove only this `pin.hash` from the
mounted SD card; initialization restores the default PIN. The desktop tool
must preserve all other configuration and owner data.

Per-system game visual defaults are Original. The UI offers Original and Use
System Default only. Candidate filters remain unavailable until actual device
capabilities, representative ROM behavior, and speed are validated. This is a
deliberate device-validation boundary, not a general shader interface.

Phase 4 implementation, automated verification, Blue deployment, and the
owner acceptance checklist are maintained in [Phase 4 Handoff](PHASE4-HANDOFF.md).
Automated and passive device evidence are not physical acceptance.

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
Automatic resume states are reused only when ROM, core, and state fingerprints
match. Mismatched states are preserved and automatic state loading/saving is
disabled until a parent resets that game's resume point. Reset Resume Point
removes only the selected game's `.auto` file and validation metadata. Other
RetroArch state files, native `.srm` saves, and equivalent native progress are
kept. Kid Mode enables RetroArch's SRAM overwrite guard.

## Music and video

Now Playing is artwork-first, with per-track artwork, title and available
artist/album information, progress/time, track count, shuffle state, and
controller hints. Track Selection uses a five-row vertical artwork list that
follows the accepted Parent Center row geometry and scroll conventions. Each
row shows title, artist, artwork, a selection highlight, and a separate play
marker for the current track. Visible-row artwork and metadata are cached;
missing track artwork falls back to playlist art, and missing artist metadata
uses “Unknown artist.” Playback continues while browsing. The list opens with
the current track selected; Up/Down navigates, A plays the selected track from
zero, and B returns to Now Playing without changing tracks. D-pad Left/Right
are inactive in this screen, while L/R remain previous/next. Textures are
cached and progress is refreshed once per second. A playlist has one listening
session checkpoint (`KIDDOS_MUSIC_STATE_V1`): the last active track path and
position. Reopening a playlist may resume that pair; explicit selection,
previous/next, shuffle, and natural progression start destination tracks at
zero. Pause/resume continues the current player position. Existing V1
checkpoint files remain readable and are not migrated or rewritten merely to
change this interpretation. Shuffle preference remains in its separate
per-playlist options file and resolves after track reorder. Shuffle defaults
off; playlists always loop.
D-pad Left/Right do not control music; manual music seeking was removed. Movie
and TV seek controls remain unchanged.

The 4.5A Now Playing screen reserves separate title and artist regions and fits
rendered text inside each region. Its five evenly spaced control groups are
shuffle, previous, play/pause, next, and track selection, labeled with X, L,
A, R, and START. Shuffle uses a lightweight SDL icon; previous/next are clear
track-skip controls. The Track Selection screen uses a clipped,
smoothly scrolling five-row list instead of grid pagination. B is inert in Now
Playing and returns from Track Selection without changing the selected track.
Music Pocket Mode uses the verified LDO1 supply handoff in the Linux DTB:
`vcc_bl` is owned by pwm-backlight, so the stock backlight driver's
`bl_power=4` operation switches the physical backlight supply off. This
preserves logical brightness. During music, the hardware service dims to its
minimum after 10 seconds and powers off/locks after 15 seconds. Short power
press toggles pocket state; long hold follows the configured power action.
Normal brightness restoration is parent-limit clamped. The owner first
observed repeated physical off/on cycles with the corrected DTB and experimental
kernel, then physically accepted normal brightness and repeated backlight
off/on behavior on the original stock kernel with the same corrected DTB. This
is the frozen Phase 4.5 pairing; its exact checksums and offline rollback
procedure are recorded in the Phase 4.5 handoff.

The video engine and its MPV configuration were not redesigned. Movie and TV
pause, seek, resume, L/R episode controls, guarded ALSA output, and hardware
controls continue through existing paths. The music player retains existing
automatic dimming.

## Parent and child boundaries

Parent Center remains PIN-protected. Category and game-settings submenus are
entered with A; there is no X-only game-settings shortcut. Reset Resume Point
uses a separate confirmation screen. RetroArch menus stay disabled during
gameplay. The Games menu controls master Easy Mode and opens the artwork-based
game list; per-game settings open from that list. Parents filter the
exact-match cheat list by Recommended, All, or Enabled using Left/Right and
toggle choices with A. Master Easy Mode, per-game assistance and each cheat
are independent persistent controls; a code applies only when all three are
On. During launch, the frontend writes a game-specific RetroArch `.cht` file
and enables `apply_cheats_after_load` only when the three gates allow a selected
cheat. The standard RetroArch menu and cheat hotkeys remain disabled in Kid Mode.

The reproducible offline catalog is generated from pinned
`libretro/libretro-database` commit `349eee8f742f3990570f210b2f15da7614acab88`
and that revision's No-Intro DAT files. Runtime matching requires the
canonical platform folder, supported raw-ROM extension, exact byte size and
SHA-1; the catalog also retains exact MD5 and source title/revision for audit.
Core library/file are validated against `GamePlatform.hpp`. There is no
title-only, fuzzy, ZIP or cross-platform match. The executable pins the full
catalog digest and verifies each chosen upstream CHT block before parsing.
Placeholder-only upstream codes are not offered. Attribution and CC BY-SA 4.0
license stay with the package. Arcade/FBNeo remains excluded until archive-set
identity and its separate activation mechanism are verified. See the current
[catalog expansion report](overnight/2026-12-11-game-assistance-catalog-expansion.md).

The prior RetroArch config precedence defect was fixed by removing duplicate
managed keys before writing the authoritative cheat path and apply flag.
Regression coverage checks the effective output, all three gate combinations,
settings persistence, exact/near-miss identities, revision rejection, core
mismatch and CHT activation-file generation.

## Verification boundaries

Host and ARM64 builds, catalog/navigation/music/progress tests, shared audio
policy tests, the hardware-service tests, RetroArch input/profile checks, and
incremental deployment checks are tracked in
[Phase 3 Handoff](PHASE3-HANDOFF.md). Automated results and passive Blue
health checks are not physical acceptance. The owner performs one consolidated
handheld evaluation before newly enabled cores or player behavior are called
accepted.
