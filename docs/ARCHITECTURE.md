# Retro KiddOS frontend architecture

This document describes the device-first SDL frontend after the November 2026
architecture refactor. It records current responsibility boundaries and
distinguishes implemented behavior from prepared extension points.

This is the **KiddOS application architecture**, not the architecture of the
entire device platform. Project ownership and the intended separation from
Retro Pixel Foundation are documented in
[PROJECT-BOUNDARIES.md](PROJECT-BOUNDARIES.md).

The current frontend still contains stock-firmware-specific service
integrations. Their presence is part of the compatibility baseline; this
document does not claim that the platform interfaces have already been
fully separated or implemented by Foundation.

## Application flow

`main.cpp` is intentionally a small entry point. `Application` owns the
application-level state and runs the established lifecycle:

1. Initialize the PIN store.
2. Create SDL/UI resources.
3. Process input, navigation, screen actions, and asynchronous service results.
4. Destroy UI resources before launching a selected game.
5. Return to the Games library after the emulator exits.

The existing firmware, emulator launcher, and service processes remain in
place. This refactor does not replace the operating system or emulator stack.

## Source responsibilities

| Source | Responsibility |
|---|---|
| `main.cpp` | Process entry point only |
| `Application.hpp/.cpp` | Application lifecycle, SDL event polling/dispatch, screen coordination, shared application state, top-level error handling, external media handoff, and game launch/return lifecycle |
| `Input.hpp` | Translate physical joystick button IDs into semantic actions |
| `Navigation.hpp` | Current screen and System Menu return destination |
| `LibraryGrid.hpp` | Two-column grid selection and bounds handling |
| `LibraryNavigator.hpp` | Games/Music/Movies section order and selection reset; no shared media-item model |
| `app/ParentCenter.hpp/.cpp` | Parent Center menu and feature state: category, slot and library selection, artwork-backed discovery, assignment, clearing, and slot persistence orchestration |
| `security/PinWorkflow.hpp/.cpp` | Parent PIN unlock/change state machine |
| `security/pin_store.h/.cpp` | PIN persistence and hash verification |
| `services/MusicWorkflow.hpp/.cpp` | Music playlist playback orchestration, track navigation, looping, pause/resume, and player handoff |
| `services/MediaPlaybackWorkflow.hpp/.cpp` | Movie and TV selection bounds, validation, and launch orchestration |
| `UI.hpp/.cpp` | SDL resource ownership, UI initialization/cleanup, shared status, and device-service/UI coordination |
| `screens/GameScreens.cpp` | Games carousel, selected-game screen, game information, and artwork refresh |
| `services/GameCatalog.cpp/.hpp` | Loads the shared device-side Python catalog and maps its four slot assignments into frontend game models |
| `screens/SystemScreens.cpp` | System Menu, shutdown confirmation, and PIN rendering |
| `screens/ParentScreen.cpp` | Parent Center menu, slot, and library rendering |
| `screens/WifiScreen.cpp` | Wi-Fi settings/password rendering and on-screen keyboard interaction |
| `screens/ScreenState.hpp` | Wi-Fi screen state, media browser selections, and shared status-bar state |
| `app/NavigationController.hpp/.cpp` | Screen-specific semantic input handling and navigation decisions; returns commands for game/movie/TV launch and shutdown while leaving SDL event polling and application lifecycle in `Application` |
| `app/PinScreenController.hpp/.cpp` | PIN screen interaction around `PinWorkflow`: unlock/change setup, digit and cursor input, submission, error state, and prompt resource refresh |
| `app/MusicBrowserController.hpp/.cpp` | Music playlist and track selection movement, scrolling, playlist opening, and selection preservation/reset |
| `app/MusicPlaybackController.hpp/.cpp` | Music playback UI coordination: selected-track playback, previous/next/automatic advancement, pause, Now Playing return-screen state, and playback text/artwork refresh |
| `app/CatalogRefreshController.hpp/.cpp` | Polls the slots file for changes and reloads game, movie, music, and TV catalogs; presentation refresh remains in `Application` |
| `services/*` | Device operations: game launch, battery, Wi-Fi, parent management, and power |

## Input contract

The handheld's physical controls are represented as semantic actions:

- D-pad: `Up`, `Down`, `Left`, `Right`
- A: `Confirm`
- B: `Back`
- Start: `Start`

`Input.hpp` contains the physical joystick-button translation. The SDL keyboard
event path remains a desktop/development compatibility path; it is not part
of the handheld's physical input abstraction. The Wi-Fi password keyboard is an
on-screen UI operated with the D-pad and A. `SDL_QUIT` remains a runtime/window
safety event. The existing PIN joystick-hat path is preserved.

The verified physical button IDs are B=0, A=1, Up=8, Down=9, Left=10,
Right=11, and Start=13. No L/R shoulder IDs are assumed.

## Navigation and library boundaries

`Navigation` owns the current screen and remembers the screen that opened
the System Menu. `NavigationController` handles semantic screen-specific
actions and navigation decisions. `Application` remains responsible for SDL
event polling and dispatch, applying screen transitions, coordinating
application-wide state, and acting on launch/shutdown commands returned by
the controller.

`LibraryGrid` owns selection behavior. `LibraryNavigator` owns the order
Games → Music → Movies and resets the grid selection when changing sections.
Each section owns its own content model and rendering; no generic media model
is introduced. Games, Music, and Movies are represented in the library
navigation, with TV Shows available through the media experience. The
navigation model remains separate from the individual media workflows. Physical L/R section switching remains unwired until the handheld's
shoulder-button IDs are identified and verified.

## Device-side game catalog integration

The native `KiddosLibrary` service in
`device/working-ui/services/LibraryData.cpp` discovers eligible content
directly beneath `/storage/roms`. It validates resolved paths against the ROM
root, ignores hidden paths, and requires the category's artwork and content
requirements before an item appears in Parent Center.

The current native game reader offers raw `.gb` and `.gbc` files with
matching artwork. Movies are individual files in `movies/`; music playlists
and TV shows are immediate child directories in `music/` and `tvshows/`.
Playlist tracks and show episodes are discovered recursively inside their
respective containers.

Four stable slot references per category are persisted in
`/storage/.config/kiddos/slots.conf`. The file begins with
`KIDDOS_SLOTS_V1`; references are relative to the ROM root. The native slot
manager loads and saves these references without maintaining a second
catalog database. Parent Center assignment operations do not move or delete
media files.

The legacy browser Remote Management service and Python catalog are not
part of the current architecture. Wi-Fi remains a separate device service.

## State and resource ownership

Wi-Fi interaction state is grouped in `KiddosScreens::WifiState`; battery and
connection indicator values are grouped in `StatusBarState`. Device operations
remain in the existing service layer. Screens render and coordinate those
services without taking ownership of their process or system lifecycle.

SDL windows, renderers, joystick handles, fonts, textures, and text textures
remain owned by `UI`. `openUI()` and `closeUI()` remain the single lifecycle
boundary for those resources. Screen renderer modules do not initialize or
shut down SDL independently.

## PIN workflow

`PinWorkflow` owns the four-digit entry state, cursor, error state, and the
Unlock → Current PIN → New PIN → Confirm PIN flow. `PinScreenController`
coordinates PIN screen input, workflow submission, and prompt-resource
refresh. `Application` retains screen transitions and application lifecycle
decisions. `pin_store.h` remains the persistence boundary and was not rewritten.

## Extracted workflows and controller boundaries

`ParentCenterController` in `app/ParentCenter.hpp/.cpp` owns Parent Center
menu selection and feature state and operations: loading and saving the four
slot assignments, category selection, slot/library selection and scrolling,
artwork-backed library discovery, assignment, and clearing.
`ParentScreen.cpp` renders the Parent Center menu, slots, and library.
`Application` coordinates the screen and retains SDL event dispatch,
application-wide state, Wi-Fi handling, and lifecycle responsibilities.

`PinWorkflow` in `security/PinWorkflow.hpp/.cpp` owns PIN entry and change
state transitions. `PinScreenController` coordinates screen input, workflow
submission, and prompt-resource refresh. `pin_store.h/.cpp` remains the
persistence and verification boundary. `Application` coordinates screen
transitions based on workflow outcomes.

`MusicWorkflow` in `services/MusicWorkflow.hpp/.cpp` owns music playback
orchestration, including playlist/track state, launching, resume and
navigation behavior, looping, pause, and player handoff.
`MusicBrowserController` owns playlist/track selection and playlist-opening
behavior. `MusicPlaybackController` coordinates playback actions with Now
Playing screen state and refreshes playback text/artwork resources.
`Application` retains SDL resource lifecycle, rendering, screen transitions,
and external media handoff orchestration.

`MediaPlaybackWorkflow` in
`services/MediaPlaybackWorkflow.hpp/.cpp` owns movie and TV selection
movement, selection validation, and launch dispatch. Catalog loading,
SDL rendering, screen transitions, and music handoff remain with their
existing owners. TV selection remains limited to the four Parent Center
slots; movie selection retains the existing catalog validation behavior.

`CatalogRefreshController` polls the slots file at a one-second interval,
detects file replacement/modification, and reloads the four catalogs. A
failed reload is retried; only a successful reload updates the remembered
file version. `Application` performs the corresponding artwork/text refresh
and selected-game screen correction after a successful poll.

`NavigationController` handles screen-specific semantic actions, including
Back/Confirm/directional/Start behavior and PIN hat input. It returns
high-level launch/shutdown commands; `Application` performs external launch,
shutdown, SDL event dispatch, and lifecycle work.

These boundaries are deliberately focused. They do not introduce a generic
media framework or move SDL/UI ownership into service classes.

## Build and verification

The refactored frontend was built successfully for ARM64 using the project's
external build workspace and the `aarch64-linux-gnu-g++` cross-compiler. The
build output was an AArch64 ELF executable with the expected SDL2, SDL2_image,
and SDL2_ttf runtime dependencies.

The host-side test suite includes eleven focused runners:
- `tests/run-architecture-tests.sh` — input mappings, navigation, grid
  behavior, and architecture boundaries.
- `tests/run-library-data-tests.sh` — SD-card library discovery and data
  behavior.
- `tests/run-pin-store-tests.sh` — PIN persistence and verification.
- `tests/run-music-workflow-tests.sh` — music playback workflow behavior.
- `tests/run-media-playback-workflow-tests.sh` — movie and TV playback
  selection, validation, and launch behavior.
- `tests/run-music-browser-controller-tests.sh` — playlist and track selection.
- `tests/run-parent-center-menu-tests.sh` — Parent Center menu selection.
- `tests/run-pin-screen-controller-tests.sh` — PIN screen controller behavior.
- `tests/run-music-playback-controller-tests.sh` — music playback controller behavior.
- `tests/run-navigation-controller-tests.sh` — navigation command policy and navigation behavior.
- `tests/run-catalog-refresh-controller-tests.sh` — catalog polling, reload, and retry behavior.

All eleven runners passed during the November 28, 2026 controller extraction
milestone. The NavigationController runner covers its static command policy
and navigation behavior; the ARM64 build additionally verifies that the
controller implementation compiles and links.

The earlier refactored executable was deployed to RPPBLUE on November 19,
2026. The device checksum matched that milestone's local ARM64 build:

`1238648b823a2f09342bb646d5aee6f135a8d426647ea2b7bd6c7b5825bb3508`

On-device regression checks covered startup/rendering, navigation, System Menu
and return behavior, game launch/return, shutdown confirmation, Parent Mode
and PIN workflows, Wi-Fi settings/password keyboard, and battery/charging
indication. All reported checks passed.

This validates the blue device's configuration at that historical milestone,
not portability to other devices or firmware versions. The deployment
script's automated health check only verifies that the systemd service
remains active after launch; it does not replace visual, controller, or
workflow testing on the handheld.

### November 28, 2026 — media playback workflow extraction

Commit `20500fb` (`Extract media playback workflow`) extracted movie and TV
playback orchestration into `MediaPlaybackWorkflow`. The five host-side test
suites passed (118 checks), and the ARM64 build completed with no GCC
warnings. The build was deployed to RPPBLUE using the existing build and
deployment scripts.

The deployed executable SHA-256 was:

`dc447d614793ba570b0efebb15f70405894617b0f7194f47aecb4affd7bc95e9`

The device executable checksum matched the local build. On-device smoke
testing passed for startup and controls, Parent Center PIN entry, Movies
and TV Shows navigation, movie and TV launch/return behavior, music
playback, and game launching. This verification applies to RPPBLUE and the
tested firmware/device configuration.

### November 28, 2026 — application controller extraction

Commit `2966380` (`Extract application feature controllers`) extracted
navigation, PIN screen, music browser, music playback, and catalog refresh
responsibilities into focused controllers. Parent Center menu behavior and
Parent Slots/Library rendering were also moved out of `Application`.

All eleven host test runners passed. The ARM64 build completed successfully
using the existing build script. The executable was deployed to RPPBLUE
using the existing deployment script; its SHA-256 was
`b6a4f50cef5a21e4f48bb4b3e5667009210c76ac0603516e65e538a295b83e45`.
The deployment script verified the staged and installed checksums, and
on-device smoke testing was confirmed successful. This verification applies
to RPPBLUE and the tested firmware/device configuration.

## Deployment boundaries and remaining work

The deployment target is the blue device RPPBLUE. The deployment script backs
up the existing executable before replacement and verifies the staged SHA-256.
Keep the printed backup path for manual rollback if a visual or input
regression is found.

The following remain outside the current implementation:
- Multiplayer workflows, including Pokémon trading and head-to-head play.
- A graphical parent-side SD-card preparation/organizer application.

Do not add generic frameworks or media abstractions ahead of a concrete
user-facing need. Preserve existing firmware services and prioritize changes
that make it easier for the children to play games together.
