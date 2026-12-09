# KiddOS Media Manager

KiddOS Media Manager is a desktop companion for managing shared entertainment and an arbitrary number of KiddOS handhelds. Arch Linux is the Christmas development and deployment platform. Windows remains a first-class future target for the same Python/PySide6 application core; Windows packaging and physical acceptance are deferred until after Christmas. On first run select a local fixed directory for the library, database, artwork and preparation cache. Keep enough free space for preparation and retained media.

## Arch Linux development

Arch is the primary development host. The app core, library, media preparation, catalog export, and synchronization engine are Python/PySide6 code shared with Windows. Platform-specific removable-volume discovery stays in `kiddos_manager.volumes`. Do not run the application as root. Provisioning is a separate privileged host operation; ordinary library sync only writes inside the selected GAMES mount.

Install the host tools and create an isolated virtual environment from the repository root:

```sh
sudo pacman -S --needed python ffmpeg exfatprogs util-linux mtools dosfstools e2fsprogs cmake udisks2
python -m venv build/phase5-arch/venv
build/phase5-arch/venv/bin/python -m pip install --only-binary=:all: -r desktop/requirements-arch.txt
build/phase5-arch/venv/bin/python -m pip check
```

Launch the manager with a local library directory:

```sh
PYTHONPATH=desktop build/phase5-arch/venv/bin/python desktop/main.py --library "$HOME/KiddOS-Media-Library"
```

FFmpeg and FFprobe are discovered independently from `PATH` or from the adjacent packaged binaries. Media preparation uses software encoding, so it does not depend on a particular GPU or operating system. To run the GUI smoke check without a display server, provide a disposable library directory and select Qt's offscreen platform:

```sh
QT_QPA_PLATFORM=offscreen PYTHONPATH=desktop build/phase5-arch/venv/bin/python desktop/main.py --library /tmp/kiddos-media-manager-smoke --smoke
```

Run the existing regression suite with generated local fixtures:

```sh
QT_QPA_PLATFORM=offscreen PYTHONPATH=desktop KIDDOS_TEST_FFMPEG="$(command -v ffmpeg)" \
  build/phase5-arch/venv/bin/python -m unittest discover -s desktop/tests -v
```

`desktop/tests/test_gui_widgets.py` drives actual Qt controls against an isolated temporary library and disposable regular-file-backed directories. It covers first launch, device registration and lifecycle, six-device layout, media import/preparation and category editing, card identity selection, preview, and synchronization. It does not claim exFAT semantics. The optional service and GUI exFAT suites described below require a disposable loop mount backed by the explicitly supplied image. The offscreen GUI tests verify behavior and rendered widgets, while screenshots are reviewed separately. The Windows package and storage adapter still require Windows x64 acceptance. On Linux, removable volumes are discovered read-only and identified by stable device properties as well as the GAMES filesystem identity. Never target a physical block device in a test; provisioning tests use assignment-owned regular files.

Artwork and mounted-share regression results, including the skips in the latest
run and exact physical-acceptance limits, are in the [artwork/network acceptance
report](../docs/overnight/2026-12-08-artwork-network-acceptance.md).

Run the direct Qt widget acceptance tests with:

```sh
QT_QPA_PLATFORM=offscreen PYTHONPATH=desktop KIDDOS_TEST_FFMPEG="$(command -v ffmpeg)" \
  build/phase5-arch/venv/bin/python -m unittest desktop.tests.test_gui_widgets -v
```

The UX test can save synthetic-content screenshots outside Git by setting
`KIDDOS_UX_SCREENSHOT_DIR=build/ux-acceptance/screenshots` for that command.

## Everyday workflow

The left navigation provides **Overview**, **My Devices**, **Shared Library**,
**Activity**, and **Settings**. A fresh library starts with no device profiles
and no entertainment. Import can happen before adding a handheld; a device can
also be registered before importing media.

1. Insert a compatible KiddOS card. The Overview offers a guided registration; previously registered cards are recognized by their saved device profile and card identity. Name the profile and optionally choose an accent. Device names are editable labels; renaming does not change the card identity or collection.
2. Add entertainment in **Shared Library**. Import the source once, edit its title or artwork, and choose which handhelds use it. Movies, tracks and episodes are prepared in the background using the compatible default profile. For music, import tracks and create a playlist; for TV, import episodes and create a season. Standard folder names such as `Show Name/Season 01` prefill editable show and season details. Use **Edit order** to set playlist or episode order.
3. Open a device from **My Devices**. Its dashboard shows Games, Movies, Music and TV Shows, with counts, featured items, connection state, free storage and sync status. Add content from the shared library, remove only that device's assignment, or choose a featured item.
4. Select **Sync** on the device dashboard. KiddOS checks the registered card, shows planned additions, updates, removals and available space, then confirms before applying changes. If interrupted, reconnect the same card and use the recovery action. A cancelled transfer keeps its recovery record.
5. After a verified sync, select **Safely remove card** on Linux and wait for the operating system confirmation. On Windows, use **Safely Remove Hardware**. Reader power-off is reported only when the system confirms it.

### Network source media

Use **Import files** or the season/playlist folder workflow to select sources
from an SMB/CIFS share mounted in Linux. On Windows, the native file picker
accepts UNC locations such as `\\media-pc\Movies\Film.mkv` and mapped drives.
Media Manager stores the selected source path in the library and reads it in
place; it does not copy or modify the original source. Prepared outputs and
artwork are cached under the local library. An unavailable share keeps its
stored reference, reports that it needs reconnecting, and can be retried after
the share returns. No SMB client or share credential manager is bundled.

### Automatic artwork

Artwork search starts during individual imports and when a playlist or season
is completed. Games use exact `Named_Boxarts` entries from Libretro for the
eight console systems. Arcade imports use ArcadeDB's exact MAME set lookup,
preferring an authentic promotional flyer. The optional Skyscraper command-line
tool can provide a per-ROM fallback across all nine systems: TheGamesDB for
consoles and ArcadeDB for arcade. It is invoked with a disposable cache and
configuration, and original ROMs are never changed. Install a supported
Skyscraper build on `PATH` or set `KIDDOS_SKYSCRAPER` to its executable; normal
Libretro and ArcadeDB lookups do not require Skyscraper or ScreenScraper
credentials. TheGamesDB's public lookup is limited to 1,000 requests per IP per
month and its current policy may require a personal API key for higher limits.
No ScreenScraper developer credentials are bundled or borrowed. Movies
continue to use TMDB title-and-year matches. Music uses embedded covers first, then tagged
MusicBrainz release IDs or exact album/artist matches through Cover Art Archive.
TV uses TVmaze show and season metadata. No general-purpose image search is
used for covers.

The game-specific provider map and live Qt acceptance limitations are recorded
in [Games artwork pilot acceptance](../docs/overnight/2026-12-08-games-artwork-pilot.md).

TMDB needs a personal API Read Access Token. Get one by signing into TMDB,
opening account **Settings → API**, and applying for the free developer API key;
the read token is listed in that API settings page after accepting TMDB's terms.
Open **Settings → Artwork provider settings…** and paste the token. KiddOS saves
it to the operating-system keyring and sends it only as a TLS Bearer header.
ScreenScraper arcade fallback needs a free ScreenScraper account plus developer
ID/password requested through its forum; these application credentials are
separate from your personal ScreenScraper account login. The personal login is
optional and may raise the request quota. Enter credentials in **Settings →
Artwork provider settings…** and use **Test ScreenScraper connection** to check
the values currently in the dialog. The check runs in the background and shows
only an authentication status; it does not read saved secrets from the keyring
or display them. Replace credentials by entering their new values and saving;
use the separate removal options to clear the application credentials or your
personal account login. Secrets stay in the operating-system credential store
(including Windows Credential Manager where available), never in the media
library or repository. Do not put credentials in support messages or source
files. The rest of Media Manager remains usable without provider credentials or
an internet connection.

Only exact title/year or provider-identified game results are eligible for
automatic selection. Corrected search terms are passed to the provider;
ambiguous candidates remain in the artwork-choice dialog with the source media
title, preview, provider details, an editable search field, **Search artwork**,
and a local image fallback. Press Enter or the button to search. Search
progress, provider failures and zero-result states appear in that dialog. If
no suitable cover exists, the app reports that no verified match was found.
Mixed music playlists create a local collage from available
album covers. Acquired artwork is stored once in the shared local cache and
reused by assigned devices. Provider attribution and rights remain associated
with each item. TMDB's attribution is shown in **About**; its API use is free
only for non-commercial use with attribution, and a commercial release needs a
separate license. See the [provider assessment](../docs/desktop-artwork-and-network-sources.md).

To replace a card, open that device's sync page and choose **Replace card**.
This explicit operation retains the previous card registration and manifest in
history, keeps the device's collection, and binds only a new unregistered card.
Removing a device from **My Devices** archives its profile so it can be
restored in Settings; it does not erase the card or delete shared entertainment.

### Existing library migration and Blue registration retry

The first launch on a schema-version-1 library makes a verified SQLite backup
beside the database (`library.sqlite3.pre-v2-*.bak`) before the transactional
dynamic-device migration, then a second verified backup
(`library.sqlite3.pre-v3-*.bak`) before the artwork/source metadata migration.
A schema-version-2 library receives the pre-v3 backup before that migration.
Existing profiles inferred from prior device-key records, card
identity reservations, accepted manifests, collections, featured picks,
activity, preferences, and pending synchronization recovery are retained. A
failed migration rolls back and leaves the original schema available. No
development test uses the owner's real library.

For the owner's pending Blue registration, launch the new application using the
same library directory so the reserved card identity migrates with the rest of
the data. Insert Blue's existing GAMES card, open **My Devices** and select the
migrated Blue profile. If the UI says registration needs finishing, choose
**Finish registration** and confirm. The retry writes the already-reserved
identity to the existing empty KiddOS control directory; it does not create a
new marker manually or format the card. Stop if the UI reports another device,
a duplicate identity, or an ambiguous card. Preserve the migrated database and
its pre-v2 and pre-v3 backups for review.

Linux card publication uses `renameat2(RENAME_NOREPLACE)`: it atomically moves
the staged file while refusing an existing destination, without requiring
exFAT hard-link support. Windows keeps its existing no-overwrite rename path.
The Linux SyncEngine does not create hard links or symlinks, change POSIX mode
bits/ownership, or depend on extended attributes. It uses ordinary file and
directory operations, file flushes, and intentional atomic replacement for the
card manifest.

`desktop/tests/test_exfat_integration.py` exercises the SyncEngine on an actual
exFAT mount backed by an assignment-owned regular file. It checks the loop
device maps to the exact supplied file before running. It covers incremental
replacement, collision refusal, interrupted recovery, no-overwrite metadata
publication, and preservation sentinels for saves, preferences, and runtime
files. Do not run this test against a physical device; run the Python test
process as the normal desktop user.

`desktop/tests/test_gui_acceptance.py` drives the Qt device and volume pickers,
new-device registration, migrated Blue recovery, repeated selection refresh,
media import/preparation, all four category exports, incremental removal,
sync confirmation, and removal/reconnection workflow. It requires the same
explicit exFAT mount/image variables plus `KIDDOS_TEST_FFMPEG`; it verifies the
mount maps to the supplied loop image and writes only within uniquely named
test directories on that volume. Run as the normal desktop user with
`QT_QPA_PLATFORM=offscreen`:

```sh
QT_QPA_PLATFORM=offscreen PYTHONPATH=desktop \
  KIDDOS_EXFAT_TEST_ROOT=/path/to/disposable/exfat/mount \
  KIDDOS_EXFAT_TEST_IMAGE=/absolute/path/to/the/matching-loop-image \
  KIDDOS_TEST_FFMPEG=/usr/bin/ffmpeg \
  build/phase5-arch/venv/bin/python -m unittest desktop.tests.test_gui_acceptance -v
```

The December 8 UX branch exFAT run and complete regression results are recorded
in the [exFAT acceptance report](../docs/overnight/2026-12-08-ux-exfat-acceptance.md).

Source files remain in their original locations. Prepared output and artwork are
reused by the shared library when possible. A playlist order change changes its
installed ordinal filenames and may affect an existing handheld listening
checkpoint. The manager preserves handheld preferences and saves during media
sync. Arcade ROMs that cannot be identified remain in review; do not bypass the
existing platform validation. The candidate encoding profile still requires
physical playback qualification.

On Linux, safe removal asks UDisks to flush and remove the freshly revalidated
selected removable disk. Windows continues to use Safely Remove Hardware. The
Windows adapter binds registration to a Windows volume GUID and a dedicated
on-card logical ID. A reformatted or differently enumerated card can require
support. Two observed matching markers block synchronization. A lone exact
clone can be indistinguishable if Windows reports identical evidence. The
application does not back up saves or control handheld settings.

## Compact factory provisioning on Linux

The factory provisioner is a separate host operation, not an ordinary library
sync action. It has a dry-run by default and accepts production targets only as
an explicit `/dev/disk/by-id/` whole-disk link. It requires a removable-device
identity (WWN or serial), an unmounted card with no recognized disk/filesystem
signatures, capacity of at least 7,948,206,080 bytes, and an exact destructive
confirmation. Keep the SD card in a separate reader; do not attach a handheld.
The provisioner rejects system disks and mounted targets. No physical target
was modified by the host-side regression work. The owner has since provisioned
and booted the disposable 8 GB SD card; the physical milestone and final
geometry-verification correction are recorded in the
[acceptance follow-up](../docs/overnight/2026-12-08-reused-card-write-safety.md).
The read-only native SD identity probe is recorded in the
[compatibility follow-up](../docs/overnight/2026-12-08-native-sd-reader-fix.md).

USB readers retain the Linux `RM=1` and stable WWN/serial checks. Native MMC
readers may report `RM=0`; provisioning accepts those only when sysfs reports
card type `SD` and the full CID, product name, and serial agree with `lsblk`
and the exact `mmc-<name>_<serial>` by-id link. Embedded eMMC (`type=MMC`),
NVMe, missing or conflicting identity fields, and ambiguous paths are rejected.
Media Manager applies the same SD type/CID/name/serial checks when discovering
a mounted native SD library card and includes its CID in the revalidated card
binding.

The tested artifact bundle is generated locally by
`tools/release-image/create-compact-artifacts.py` into
`build/compact-release/20261208-candidate-v2/`. It remains a candidate until
the owner completes physical boot acceptance. Filesystem growth requires
`exfat-resize` v2.1.2; its source build used commit
`4fa6385d6c53d2bcd8e34e4d72a3eb701facacc1`:

```sh
git clone https://github.com/huven/exfat-resize.git build/phase4-deps/exfat-resize-src
git -C build/phase4-deps/exfat-resize-src checkout 4fa6385d6c53d2bcd8e34e4d72a3eb701facacc1
cmake -S build/phase4-deps/exfat-resize-src -B build/phase4-deps/exfat-resize-build -DCMAKE_BUILD_TYPE=Release
cmake --build build/phase4-deps/exfat-resize-build --parallel 2
```

For physical acceptance, identify the intended disposable SD card by its exact
stable by-id path and confirm its capacity. The target must have no recognized
partition or filesystem signatures and no mounted partitions. It may contain
residual data: the provisioner explicitly writes zero bytes from the compact OS
component, all exFAT boot/FAT metadata, and every allocated GAMES cluster. It
does not assume that signature removal or discard erased the card. Unallocated
GAMES clusters are left untouched because their contents are outside the
filesystem's live metadata and file data. The initial dry run prints the
resolved hardware identity:

```sh
lsblk --paths --bytes --output PATH,TYPE,SIZE,MODEL,SERIAL,WWN,TRAN,RM,RO,FSTYPE,LABEL,MOUNTPOINTS
python tools/release-image/provision-compact.py \
  --artifacts build/compact-release/20261208-candidate-v2 \
  --target /dev/disk/by-id/REPLACE_WITH_THE_SELECTED_CARD
```

After independently confirming the intended card is unmounted, replace the
placeholder with its exact by-id path and `<stable-identity>` with the identity
shown by the dry run. Native SD cards use their verified CID-derived identity;
USB readers retain their removable flag and serial/WWN checks. This typed
confirmation is required for every production provisioning run:

```sh
sudo env KIDDOS_EXFAT_RESIZE="$PWD/build/phase4-deps/exfat-resize-build/exfat-resize" \
  build/phase5-arch/venv/bin/python tools/release-image/provision-compact.py \
  --artifacts build/compact-release/20261208-candidate-v2 \
  --target /dev/disk/by-id/REPLACE_WITH_THE_SELECTED_CARD \
  --confirmation 'KIDDOS PROVISION <stable-identity>' --apply
```

The success summary reports host payload bytes submitted for the OS component,
required GAMES ranges, and final MBR write. Those counts include zero data sent
to clear old contents; they are not estimates based on sparse file allocation.
The provisioner reads back and hashes those ranges, validates filesystem
integrity from actual read-back data (and the refreshed physical partitions),
and only reports safe removal after UDisks confirms power-off. Free GAMES
clusters are neither written nor included in the sparse read-back check image.

Provisioning is not yet launched from a Media Manager GUI wizard, and the
Windows provisioner is not implemented. The selected target must pass the
signature-free, unmounted-device checks; existing KiddOS cards remain in the
separate, non-reformatting **SD Card Sync** flow. If provisioning is
interrupted, keep the card out of the handheld, inspect the retained
`build/kiddos-scratch/failed-*` log, erase/reinitialize that disposable card
with a trusted host disk utility, then rerun from the beginning. This operation
has no on-card resume mode.

Artwork search is automatic when online and locally cached artwork remains
available offline. Network or match failures leave the item usable in the
library and offer a local artwork choice or a later search retry. Search and
cache behavior, provider coverage, attribution, and current limitations are
documented in the [artwork/provider assessment](../docs/desktop-artwork-and-network-sources.md).

## Build and test

Use the pinned [Phase 5A environment](../tools/phase5a/README.md). From the root:

```powershell
$env:PYTHONPATH = 'desktop'
$env:KIDDOS_TEST_FFMPEG = (Get-ChildItem build/phase5a/ffmpeg -Filter ffmpeg.exe -Recurse | Select-Object -First 1).FullName
& build/phase5a/locked/Scripts/python.exe -m unittest discover -s desktop/tests -v
# Set KIDDOS_TEST_LARGE=1 to include the optional >4 GiB disposable transfer test.
& desktop/package.ps1 -Python build/phase5a/locked/Scripts/python.exe -FFmpegBin (Split-Path $env:KIDDOS_TEST_FFMPEG)
```

The package script verifies the Windows Gyan 9.1 Essentials binaries. PyInstaller and dependency pins are in tools/phase5a/requirements-package.txt. The bundled FFmpeg/FFprobe are separate GPLv3 Windows binaries with their original notice. The package is a local Windows build for personal use. Public redistribution has separate clearance and corresponding-source work.
