# KiddOS Manage OS

The same source formats apply to Linux and Windows:

- `kiddos-os.img`: complete **fresh installation** (erases the selected SD card).
- `kiddos-os-update.zip`: **in-place update** of an existing three-partition card.

Publish the two files from the same validated Linux build:

    bash tools/release-image/publish-os-library.sh /path/to/kiddos-os.img '/path/to/KiddOS Media'

The shared library automatically supplies the appropriate file for the selected
operation, so Windows and Linux do not require different update artifacts.
Do not run an update while publishing. The existing Linux CLI flasher and
raw-image updater remain available for recovery and earlier workflows.

## Update an existing card

1. Insert a spare KiddOS SD card and open Manage OS → Update Existing OS.
2. Scan, select the target card, and verify the shared update ZIP.
3. Leave STORAGE backup enabled. Windows requires Administrator PowerShell;
   Linux uses the privileged helper and copies a GVFS ZIP locally if necessary.
4. Confirm the selected card. The updater stages and checksums boot/runtime
   files and backs up old system files on the computer, reads STORAGE without
   modifying it into a verified recovery image, then replaces and verifies files.
   The SD card only needs space for the final replacement files, not two OS copies.
5. Wait for automatic safe ejection (Windows) or unmount and flush (Linux). If automatic ejection fails, the app reports that the OS update completed but the card must not be removed until safely ejected. Then boot and test on Green.

No raw sectors are written for an existing-card update. A failed replacement
attempts rollback; loss of power/card removal during commit is not atomic. Host-side recovery files remain under KiddOS-Backups if rollback fails or the process is interrupted.

## Fresh installation (destructive)

1. Insert a blank or spare card (8 GB or larger); disconnect unrelated drives.
2. Open Manage OS → Fresh Installation, scan and explicitly select the target.
3. Verify the full image source and target capacity, then type the exact
   displayed ERASE phrase. All prior card contents will be lost.
4. The installer verifies removable-device identity and image partition layout,
   writes the image, flushes and checks SHA-256 readback.
5. If space remains, expand only GAMES, recreate its exFAT filesystem and
   restore all freshly installed runtime files/directories with verification.
6. Use safe ejection (if Linux has already fully unmounted the card, it can be
   removed) and test first boot on Green.

Linux uses the normal block tools (`lsblk`, `mount`, `parted`, `partprobe`,
`blockdev`, `udevadm`, `mkfs.exfat`, `fsck.exfat`) under pkexec. Windows uses
native disk APIs through PowerShell, requires Administrator privileges and
only offers SD/MMC or USB devices reported as removable. The Windows fresh
installer requires the reader to support taking the physical disk offline;
if Windows refuses, the operation stops before any raw writes. It is not
a fallback to unsafe mounted writes. If a fresh flash/expansion fails, do not
boot the partially provisioned card; reflash the original verified IMG on Linux.

## Qualification limits

The implementation has headless tests for device identity and removable filtering,
image layout, complete image write/readback using ordinary files, corrupt
readback, mount cleanup, update rollback, backup and content operations.
Native Windows raw disk offline/write/online, exFAT expansion, physical Linux
installation and portable ZIP update, and handheld boot require a supervised
spare-card qualification. No production cards should be used for initial tests.
