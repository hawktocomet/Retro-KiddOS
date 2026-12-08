# KiddOS Media Manager

Cross-platform development source with a Windows x64 personal release candidate. The Windows executable lives in a one-directory package. Keep its adjacent _internal folder with it. On first run select a local fixed NTFS directory for the library, database, artwork and permanent preparation cache. Keep enough free space for preparation and retained media.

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

FFmpeg and FFprobe are discovered from `PATH`. The application uses software encoding when a supported hardware encoder is unavailable. To run the GUI smoke check without a display server, provide a disposable library directory and select Qt's offscreen platform:

```sh
QT_QPA_PLATFORM=offscreen PYTHONPATH=desktop build/phase5-arch/venv/bin/python desktop/main.py --library /tmp/kiddos-media-manager-smoke --smoke
```

Run the existing regression suite with generated local fixtures:

```sh
QT_QPA_PLATFORM=offscreen PYTHONPATH=desktop KIDDOS_TEST_FFMPEG="$(command -v ffmpeg)" \
  build/phase5-arch/venv/bin/python -m unittest discover -s desktop/tests -v
```

The offscreen check proves that the Qt application constructs and closes; it does not validate visual behavior on a desktop session. The Windows package and storage adapter still require Windows x64 acceptance. On Linux, removable volumes are discovered read-only and must be identified by stable device properties as well as the GAMES filesystem identity. Never target a physical block device in a test; destructive provisioning tests use assignment-owned regular files, and the optional Media Manager exFAT test uses a verified loop mapping of its own regular file.

Linux card publication uses `renameat2(RENAME_NOREPLACE)`: it atomically moves
the staged file while refusing an existing destination, without requiring
exFAT hard-link support. Windows keeps its existing no-overwrite rename path.
The Linux SyncEngine does not create hard links or symlinks, change POSIX mode
bits/ownership, or depend on extended attributes. It uses ordinary file and
directory operations, file flushes, and intentional atomic replacement for the
card manifest.

The optional `desktop/tests/test_exfat_integration.py` exercises the SyncEngine
on an actual exFAT mount backed by an assignment-owned regular file. It checks
the loop device maps to the exact supplied file before running. Do not run this
test against a physical device; run the Python test process as the normal
desktop user.

`desktop/tests/test_gui_acceptance.py` drives the Qt device and volume pickers,
registration and retry dialogs, media import/preparation, collection
assignment, sync confirmation, and removal/reconnection workflow. It requires
the same explicit exFAT mount/image variables plus `KIDDOS_TEST_FFMPEG`; it
verifies the mount maps to the supplied loop image and writes only within its
own temporary directory on that volume. Run as the normal desktop user with
`QT_QPA_PLATFORM=offscreen`:

```sh
QT_QPA_PLATFORM=offscreen PYTHONPATH=desktop \
  KIDDOS_EXFAT_TEST_ROOT=/path/to/disposable/exfat/mount \
  KIDDOS_EXFAT_TEST_IMAGE=/absolute/path/to/the/matching-loop-image \
  KIDDOS_TEST_FFMPEG=/usr/bin/ffmpeg \
  build/phase5-arch/venv/bin/python -m unittest desktop.tests.test_gui_acceptance -v
```

1. In **Media Library** select a category and import files or a folder. Sources stay in their original locations. Titles, adjacent pictures and supported embedded track art are reused. Edit titles and replace missing or ambiguous artwork in preview. The candidate encoding profile is automatic and needs physical playback qualification.
2. For **Music · Playlists** create a named playlist, import a folder directly, or use **Edit order** to add existing tracks. For **TV Shows · Seasons** import a season folder or build it from imported episodes. Correct episode titles/order and set show artwork. Changing track order changes ordinal paths and can make a previous handheld listening checkpoint unavailable. The manager does not edit handheld preferences.
3. Add games, movies, playlists or seasons to one or more device collections. Use **Device Collections** to review and remove assignments. Collection edits leave central media and cache intact. Review uncertain ROMs; arcade remains blocked pending evidence for the installed FBNeo revision and DAT.
4. Use **SD Card Sync** only with an authorized physical test card until acceptance. Select the device and GAMES volume and explicitly register once. Review additions, replacements, removals, unchanged paths and space before applying. Source changes require re-preparation. Manual and unrelated files remain outside manager ownership. If a transfer is interrupted, reconnect the same card and review the pending transfer. Discard is available for unpublished staging. If published recovery reports a conflict, retain the card and library journal for investigation.
5. After verified completion, Linux users should select **Safely remove card**; Windows users should use **Safely Remove Hardware** and wait for its completion. Never remove the card while transfer or verification is active.

On Linux, the Sync tab adds **Safely remove card**, which asks UDisks to flush and power off the freshly revalidated selected removable disk. Windows continues to use Safely Remove Hardware. The Windows candidate binds registration to a Windows volume GUID and a dedicated on-card logical ID. A reformatted or differently enumerated card can require support. Two observed matching markers block synchronization. A lone exact clone can be indistinguishable if Windows reports identical evidence. This release offers no save backup, networking, or device-settings controls and preserves `slots.conf` and `experience.conf` during media synchronization.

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

Artwork lookup is offline by default. To opt into TMDB movie and show posters,
launch with a personal API read token available as the process environment
variable KIDDOS_TMDB_TOKEN. This sends only the requested title and year.
Multiple matches, unavailable service, missing years and missing posters fall
back to manual artwork. No token is retained in the library.
Set KIDDOS_PUBLIC_ART=1 to opt into Libretro box art for identifiable
cartridge filenames and Cover Art Archive lookup for tracks with a tagged
MusicBrainz release ID. These lookups send only the public artwork key.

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
