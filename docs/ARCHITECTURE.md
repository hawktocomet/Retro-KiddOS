# Retro KiddOS frontend architecture

This document describes the native C++/SDL2 frontend in `device/working-ui/`
and how it coordinates with `device/hardware-service/` and the target Linux
system services.

## Application flow

`main.cpp` initializes `Application`, loads PIN and catalog state, creates the
720x720 SDL2 renderer, polls gamepad and hardware-service events, and tears down
SDL before handing off playback to RetroArch (games) or `mpv` (movies, TV
shows, and music).

When playback finishes or the user holds `Select` for two seconds, `kiddos-ui`
reinitializes SDL and returns to KiddOS Home while preserving resume state.
`retropixel-server` (`device/hardware-service/`) runs continuously in the
background to manage volume limits, mute, backlight brightness, battery level,
and Music Pocket Mode.

## Main source responsibilities

| Component | Responsibility |
|---|---|
| `app/Application.cpp` | SDL2 lifecycle, gamepad/hardware event loop, screen transitions, player handoff, Home return |
| `app/NavigationController.cpp` | Semantic input routing, category paging, Parent Center and playback navigation |
| `app/ParentCenter.cpp` | Category modes, Direct Play and collection ordering, per-game progress, volume/brightness limits, themes, Wi-Fi, and settings |
| `input/Input.hpp` | Physical button mappings to semantic actions |
| `navigation/CollectionGrid.hpp` | Four-item collection grid pagination and clamping |
| `services/LibraryData.cpp` | SD card catalog discovery, artwork eligibility, `slots.conf` and `experience.conf` persistence |
| `services/GamePlatform.hpp` | Supported platform directories, extensions, and libretro core candidates |
| `services/GameCatalog.cpp` | Loads the active Direct Play game or ordered collection |
| `services/GameLauncher.cpp` | Core selection, isolated Kid Mode RetroArch profile, progress-state policy, and `Select`-hold exit handling |
| `services/GameProgressStore.cpp` | Per-ROM Resume/Fresh Start preferences, automatic-state fingerprints, and targeted reset |
| `services/MovieCatalog.cpp`, `services/TVShowCatalog.cpp`, `services/MusicCatalog.cpp` | Media catalog discovery and item identity |
| `services/MediaPlaybackWorkflow.cpp` | Movie and TV selection validation and launch coordination |
| `services/MovieLauncher.cpp`, `services/TVShowLauncher.cpp` | `mpv` IPC playback, resume, aspect-ratio cycling (`Fit`/`Stretch`/`Crop`), and live battery overlay |
| `services/MusicWorkflow.cpp`, `services/MusicLauncher.cpp` | Playlist track navigation, pause, per-playlist resume checkpoints, and `mpv` IPC |
| `services/MusicArtworkResolver.cpp` | Track sidecar artwork, embedded APIC/PICTURE extraction, and playlist cover fallback |
| `app/MusicPlaybackController.cpp` | Now Playing UI state, metadata, progress bar, and Track Selection list |
| `services/DeviceInfoService.cpp` | Read-only device info, battery level, filesystem capacity, and catalog counts |
| `services/WifiService.cpp` | Native `connmanctl` Wi-Fi scanning, connection, forget, and radio toggle |
| `ui/ThemePalette.hpp` | Eight-theme color palette shared across UI screens |
| `services/GameVisualStyleStore.cpp` | Per-system and per-game visual style overrides (Original / System Default) |
| `screens/*.cpp`, `ui/UI.cpp` | SDL2 screen rendering and asset resource management |
| `device/hardware-service` and `device/shared` | Physical audio routing, volume/brightness ceilings, Pocket Mode power-key handling, and IPC protocol |

## Navigation and catalog contract

Home presents four category tiles: Games, Movies, Music Playlists, and TV
Seasons. Each category independently uses **Direct Play** (launches the single
assigned item in `slots.conf`) or **Choose & Play** (opens the parent-ordered
4-item grid from `experience.conf`). See
[SD Card Data Contract v1](SD-CARD-DATA-CONTRACT-v1.md) for exact folder and
configuration file rules.

Parent Center is PIN-protected (`SHA-512` crypt hash in
`/storage/.config/kiddos/pin.hash`), locks automatically on Home return or
after five idle minutes, and enforces a five-second lockout after five
incorrect attempts.

## Device policies and media playback

- **Hardware service (`retropixel-server`):** Enforces parent volume and
  backlight ceilings, polls battery percentage, and grabs `rk8xx_pwrkey` during
  music playback to power down the backlight in Pocket Mode while keeping L/R
  track skip and volume rocker active.
- **Wi-Fi policy:** `kiddos-wifi-policy.sh` resets Wi-Fi to off on every boot
  until a parent explicitly enables it in Parent Center to conserve battery.
- **Game runtime:** Kid Mode disables RetroArch menus, fast-forward, and
  state hotkeys. Automatic `.state.auto` resume files are validated by ROM,
  core, and state fingerprints before loading.
- **Video & Music (`mpv`):** Movies and TV shows render an on-screen control
  bar showing playback progress, aspect mode (`VIEW: FIT`/`STRETCH`/`CROP`),
  and a live `BATTERY XX%` indicator chip. Music playlists loop continuously
  with optional shuffle and per-playlist resume checkpoints.
