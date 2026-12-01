# Retro KiddOS — Working UI

This directory contains the native C++/SDL2 frontend for Retro KiddOS on the FunnyPlaying Retro Pixel Pocket.

The application provides a child-friendly interface for launching games and playing locally stored movies, music playlists, and TV shows. It also includes an offline, on-device Parent Center for preparing the four content slots in each category.

## Current architecture

The frontend is a native C++ application. It reads the prepared media library directly from the SD card and uses a small configuration file to remember slot assignments.

The SD card is the source of truth for content. KiddOS stores slot references, not copies of the media library.

The current implementation includes:

- Four game slots, launched through RetroArch.
- Four movie slots, played through MPV.
- Four music playlist slots, played through MPV.
- Four TV show slots, played through MPV.
- Artwork-aware library discovery.
- An offline Parent Center for assigning, replacing, moving, and clearing slot contents.
- Empty slots that retain their positions; slots are never automatically compacted.
- Battery and Wi-Fi screens, plus system power controls.

Music slots represent playlists, not individual tracks. TV show slots represent shows, not individual episodes.

The Parent Center is native and works offline. The legacy browser Remote Management interface, Python management server/catalog, and their frontend service have been removed. Wi-Fi remains a separate workflow and continues to use `wifi_helper.py`.

## Play Together

Play Together is opened with **R** from Home and returns to Home with **L** or **B**. The direct multiplayer link uses the dedicated `p2p0` interface; it does not change or stop the normal `wlan0` Wi-Fi connection.

The first device that successfully creates the direct-link access point is Player 1 at `10.0.0.1`. Joining devices register with that host and receive Player 2, Player 3, and subsequent addresses in registration order. Player numbers are not derived from hostnames or device identity. A joining device uses `10.0.0.254` temporarily, then changes to its assigned address.

The host and clients exchange game inventories over the direct link. A game is offered only when every connected device reports the same ROM and RetroArch core SHA-256 hashes. The host chooses a shared game with Up/Down and A; the selection is sent to all clients, and each device launches RetroArch in the appropriate netplay role. The connection remains active when returning from a game to Play Together so another game can be selected without reconnecting.

The current network ports are UDP `39999` for player registration, TCP `40000` for inventory and launch coordination, and RetroArch netplay `55435`. Clients send a heartbeat every two seconds; the host expires an inactive TCP player after ten seconds and releases that player's address lease.

The multiplayer catalog currently contains the previously proven Sailor Moon / FBNeo pairing. Expanding the catalog and adding the family difficulty/approval rules remain follow-on work; the current shared-hash check is a compatibility check, not a substitute for those parental allow-lists. Hardware validation of the integrated discovery and launch workflow is still required.

## SD-card data and slot configuration

The data layout and artwork requirements are documented in:

[`../../docs/SD-CARD-DATA-CONTRACT-v1.md`](../../docs/SD-CARD-DATA-CONTRACT-v1.md)

The application reads slot assignments from:

```text
/storage/.config/kiddos/slots.conf
```

The file begins with this format identifier:

```text
KIDDOS_SLOTS_V1
```

It stores four ordered references for each of the four content categories. Empty entries are meaningful and must remain in place. Do not compact or reorder the file when an individual slot is empty.

Only library items that meet the artwork requirements are eligible for assignment in Parent Center.

## Service boundaries

The native library reader and slot manager own SD-card discovery and slot
persistence. The Wi-Fi service remains separate and invokes `wifi_helper.py`
for device Wi-Fi operations. Do not remove or bypass that helper as part of
unrelated library or Parent Center changes.

## Artwork refresh behavior

The library is discovered from the SD-card directory structure and artwork files.

Replacing an artwork file in place may not immediately refresh an already-loaded library entry. If artwork appears stale, reload the application or refresh the relevant library data. Avoid changing the data contract merely to work around a refresh issue.

## Build

The cross-compilation script is:

```text
build-kiddos-ui.sh
```

From this directory, run:

```bash
./build-kiddos-ui.sh
```

The script builds an ARM64 executable using the `aarch64-linux-gnu` toolchain and the required ARM64 SDL2 headers and libraries.

By default, the output is:

```text
../Build-Workspace/build/arm64/kiddos-ui
```

The build workspace can be changed for the build script with:

```bash
KIDDOS_BUILD_WORKSPACE=/path/to/workspace ./build-kiddos-ui.sh
```

The build script checks that the resulting executable is an AArch64 ELF binary and backs up an existing output before replacing it.

**Note:** The deployment script currently uses the default `../Build-Workspace` output path directly. Setting `KIDDOS_BUILD_WORKSPACE` for a custom build does not automatically change the deployment script's input path.

## Tests and local development build

The repository includes five focused host-side test suites. Run them from
this directory:

```bash
./tests/run-architecture-tests.sh
./tests/run-library-data-tests.sh
./tests/run-pin-store-tests.sh
./tests/run-music-workflow-tests.sh
./tests/run-media-playback-workflow-tests.sh
```

The workflow tests exercise the extracted music and movie/TV orchestration
without requiring SDL or the target device. The architecture and library
tests cover their respective input/navigation and SD-card data boundaries.

A desktop CMake build can be performed from the repository root:

```bash
cmake --build build-working-ui -j2
```

These checks complement, but do not replace, testing on the target device.

## Deployment

The deployment script is:

```text
deploy-kiddos-ui.sh
```

It supports deployment and rollback operations. Deployment transfers the executable and related configuration/profile files, verifies checksums, backs up existing files, and checks the application service after installation. If installation or the service check fails, the script attempts to restore the previous files.

The script's default device is:

```text
root@192.168.0.89
```

The default executable destination is a test location:

```text
/storage/roms/.kiddos/kiddos-ui
```

The script also deploys the related MPV input configuration, RetroArch
profiles, controller configuration, and early-start integration files used
by this installation. Existing files are backed up before replacement.

Use the repository's existing deployment script for device deployment and
recovery; do not manually copy binaries or configuration files around the
script's backup and verification process. The deployment target and
recovery procedure must be reviewed before each deployment.

The November 28, 2026 deployment of commit `20500fb` to RPPBLUE completed
successfully. The deployed executable checksum matched the local ARM64
build, and on-device smoke tests passed for startup, controls, Parent Center
PIN entry, Movies/TV navigation and playback return, music playback, and
game launching. See [the frontend architecture document](../../docs/ARCHITECTURE.md)
for the build checksum and full milestone record.
