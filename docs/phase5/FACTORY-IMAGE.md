# Personal Christmas factory image integration

## Validated December 7 candidate

The WSL build completed using the exact accepted binaries, DTB, wireless module and pinned stock image. The 2,197,815,296-byte raw image fits the 7,948,206,080-byte disposable card with 5,750,390,784 bytes to spare. FAT32, ext4, MBR geometry, pre-partition boot bytes, boot files, protected SquashFS modes, embedded payload hashes, seed inventory and gzip round-trip verification passed. The seed inventory contains factory defaults and accepted runtime assets. The empty STORAGE partition retains only the first-boot resize marker and lost+found.

Artifacts are in build/factory-release/20261207, including the raw and gzip images, SHA256SUMS, manifest.txt, filesystem-validation.txt, image-content-audit.txt, seed-payload-inventory.txt and the build log. The manifest identifies source commit 7211d3d and the exact accepted component hashes. The two earlier output directories are failed builds. The final run resolved FAT filename case handling and validated SquashFS ownership by numeric ID.

| Artifact | SHA-256 |
| --- | --- |
| kiddos-christmas-2026.img | a6cef82801b1a0412a4f0541ec86d84507c102f5ee9597a2f031cb9771b3847f |
| kiddos-christmas-2026.img.gz | ba9031f6c68640a451f7d834d5dd20c7d829241268cef521b0e507f1d773c228 |

The Windows session is unelevated. Read-only preflight matched the actual image and disposable card, then rejected a deliberately wrong binding before opening a raw handle. Aligned unbuffered write, flush and read-back passed on a regular NTFS fixture. Physical raw I/O remains untested. The disposable card has received no writes. Keep it in the same reader and run this from a fresh **Administrator PowerShell**:

```powershell
Set-Location 'C:\Users\Hawk\source\Retro-KiddOS'
& .\tools\release-image\flash-test-card-windows.ps1 `
    -Image '.\build\factory-release\20261207\kiddos-christmas-2026.img' `
    -ImageSha256 'a6cef82801b1a0412a4f0541ec86d84507c102f5ee9597a2f031cb9771b3847f' `
    -DiskIdentitySha256 (Get-Content '.\build\factory-inputs\card-binding.sha256')
```

After the writer prints PASS and creates flash-readback.json, safely eject and proceed only to the clean first-boot gate below. Physical flash, read-back and boot have yet to be performed.

## December 7 initial preflight

The Media Manager candidate at 0509c26 is accepted for physical integration. The owner authorized factory-image work and raw flashing of one specific disposable USB SD card with 7,948,206,080 bytes. Windows identified exactly one matching healthy Generic- SD/MMC disk. It was disk 4, with one FAT32 volume and no visible content besides System Volume Information. Windows reported writable, non-boot and non-system. The current agent process lacks a Windows administrator token. The card stayed untouched.

The stock V1.1.3 image was retrieved from the vendor and matches the pinned SHA-256 5239be9be3de5fe0cb41451de4ae478acb574f2e9e96420b3e956127e5504acd. The input is retained in ignored build/factory-inputs/stock-v113.img. [Vendor firmware repository](https://github.com/FRetroPixel/RETRO-PIXEL---POCKET)

The initial build stopped while the four pinned inputs were still on Arch. A bounded read-only Blue SSH request timed out. The owner then transferred the retained files to build/factory-inputs and the resumed build rehashed them independently. The earlier stock validation directory contains reference fixtures.

| Required private input | SHA-256 |
| --- | --- |
| Accepted KiddOS UI | 4115713ab5a4c1615a522e76aee88b3f97da59bf6caea37fd99a40f664970cc1 |
| Accepted retropixel-server | b7798907ca044ea1cad9e130900a4dc0ccd0524729adfc4de2435eb5e24f8c24 |
| Accepted Linux DTB | 72a9e2edb56ddf5f1fb9d96c67278597683b1a5944fbdfa9462f0c3cfd1bd782 |
| Validated Aircrack 8188eu.ko | 2c151d52a9cf120653cdd04e58cacaa497f5ce0c12cda22714771f4948d136cf |

Look in the Arch release worktree for build/backlight-investigation-20261206/candidate-pwm-owned-backlight-linux.dtb and its rollback, and in the separate Build-Workspace and earlier image inputs for the binaries and wireless module. Identify copies by hash rather than by filename or mtime. Keep the accepted sources, original development tree, previous images and rollback assets. [Accepted Phase 4.5 handoff](../PHASE4.5-HANDOFF.md)

## Build environment and validations

The build uses Linux userspace tools and does not depend on Arch specifically. Arch is the shortest path to the retained inputs. Ubuntu WSL can use the same builder from a native Linux filesystem and the exact accepted binaries. Ubuntu ships SquashFS 4.6.1 in this environment. A private SquashFS 4.7.5 build with LZO and an extracted mtools/dosfstools tool set were tested under /home/hawk/source/kiddos-factory-20261207/tools without changing system packages. Use native Linux scratch to preserve permissions and avoid slow raw-file I/O through the Windows mount. Cross-compilation is unnecessary when both exact accepted binaries are supplied. [SquashFS 4.7.5 release](https://github.com/plougher/squashfs-tools/releases/tag/4.7.5)

- The real stock image has MBR FAT32 at sector 32,768 for 4,194,304 sectors, then ext4 STORAGE at sector 4,227,072 for 65,536 sectors. The compacted stock fixture is **2,197,815,296 bytes** after removing 1 MiB of verified zero padding. It retains the original pre-partition boot bytes. This is the raw size targeted by the builder.
- Stock STORAGE passed a read-only ext4 check and contains only the empty resize marker and empty lost+found. Stock FAT reported a case mismatch between the directory and BPB labels. The stock fixture passed read-only FAT checks after normalizing both BPBs. The extracted stock KERNEL matched the accepted SHA-256.
- The vendor resize script uses a 7 GiB STORAGE end, leaving little GAMES space on the test card. The personal factory builder changes the provisioning geometry only on cards from 7 GiB to under 8 GiB. On a sparse regular file sized exactly like the target, Parted left boot intact, used 2,064,384 sectors for STORAGE and allocated 9,199,616 sectors for GAMES after a 16 MiB gap. Full first-boot format, resize and reboot remain physical checks.
- Six factory tests, six resource-safety tests and four existing release integration runners passed under WSL. The factory tests exercise verified compaction, capacity and unexpected partition rejection, boot prefix, fresh STORAGE, stock resize patching and refusal of incorrect or mounted targets. Bash syntax passed. The real factory invocation exited during input preflight without creating an output directory.
- Local stock/reference evidence is in ignored build/factory-validation/. A successful factory build produces its own filesystem-validation.txt, image-content-audit.txt, seed-payload-inventory.txt, raw and gzip images, manifest and SHA256SUMS. Final checks include the exact accepted binaries/DTB, stock kernel and preserved boot components, FAT/EXT4 checks, the fresh STORAGE inventory and gzip decompression compared with the raw hash.

## Build when the retained artifacts are available

Use the updated feature branch and a clean native Linux checkout and scratch directory. Fill the variables with hashes verified above. The output directory must be new.

```sh
export KIDDOS_STOCK_IMAGE=/path/to/stock-v113.img
export KIDDOS_AIRCRACK_MODULE=/path/to/8188eu.ko
export KIDDOS_ACCEPTED_LINUX_DTB=/path/to/candidate-pwm-owned-backlight-linux.dtb
export KIDDOS_ACCEPTED_UI=/path/to/kiddos-ui
export KIDDOS_ACCEPTED_HARDWARE=/path/to/retropixel-server
export KIDDOS_BUILD_WORKSPACE=/path/to/native-linux-factory-workspace
bash tools/release-image/build.sh /path/to/new-factory-output
```

Verify SHA256SUMS in the output directory. Review the partition, filesystem, boot and seed inventories before raw flashing. Confirm no owner media, art, Wi-Fi credentials, saves, personalized settings, card marker, SSH host key or development artifact appears in the factory image. Retain both images, the manifest, checksums and rollback inputs outside Git.

## Flash and verify the designated card

Keep the disposable card in Windows while obtaining the inputs. Moving a card is unnecessary for construction. Before any flash, compare the exact capacity, reader instance, USB connection, writable status and non-boot/non-system flags with the captured Windows inventory. Verify the single initial FAT32 partition and take all other removable cards out of the writer's selection. Stop if the target cannot be matched unambiguously. Matching the drive letter or disk number alone is insufficient.

The guarded Windows writer requires an elevated PowerShell. It matches the reader, FAT volume serial, partition offset and blank initial FAT32 layout, checks both raw handles, and locks the mounted volume before dismounting or writing. It flushes the write and verifies the entire image using unbuffered read-back before recording flash-readback.json. Close Explorer windows using the card before invoking it. [Windows device handles](https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-createfilew) · [Volume locking](https://learn.microsoft.com/en-us/windows/win32/api/winioctl/ni-winioctl-fsctl_lock_volume) · [Unbuffered I/O](https://learn.microsoft.com/en-us/windows/win32/fileio/file-buffering)

The Linux route remains available. If using Arch, safely remove the **same disposable card** from Windows, move it in the identified USB reader, and compare the device's USB identifier and serial with the inventory and the card in hand. Use lsblk with NAME,SERIAL,MODEL,TRAN,RM,RO,SIZE,LOG-SEC,PTTYPE,FSTYPE,MOUNTPOINTS and udevadm info to inspect. Unmount only the verified disposable FAT32 volume if it automounted. Then run the guarded raw writer using the verified USB by-id path and serial from that inspection.

```sh
sudo python3 tools/release-image/flash-test-card-linux.py \
  /path/to/new-factory-output/kiddos-christmas-2026.img \
  RAW_SHA256_FROM_MANIFEST /dev/disk/by-id/usb-VERIFIED_READER VERIFIED_SERIAL
```

The writer requires an exclusive raw-device handle, revalidates the device identity and exact capacity before writing, and compares the image-length read-back hash after flushing and invalidating the block cache. Stop on any mismatch and preserve the logs. Leave the original production cards undisturbed. Physical raw writing and read-back remain pending.

## First-boot and Media Manager acceptance

The immediate owner gate is the clean boot in step 1. Media Manager registration, synchronization and playback are subsequent gates.

1. With the designated test handheld powered off, set its original card aside intact and use only the flashed disposable card. Connect reliable power. Let the resize and automatic reboot finish without interrupting power. Expect normal KiddOS Home with empty entertainment categories. Verify the device identity is generated locally, Wi-Fi defaults off, and normal cold boot succeeds. On return to Windows expect the RETROPIXEL FAT32, Linux STORAGE and GAMES exFAT layout. The Media Manager operates only on GAMES.
2. Open the accepted portable Windows package with a new disposable library. Import synthetic or explicitly authorized game, movie, music and season fixtures and artwork. Register the disposable GAMES volume once to the intended logical device. Review the plan, confirm the small first sync, verify it completes, and use Windows safe removal. Boot the test handheld normally and evaluate artwork, discovery, ordering and launch behavior.
3. Verify a repeated preview has no changes. Test a managed removal without affecting unrelated content, saves or Parent Center preferences. Qualify recovery and greater-than-4-GiB exFAT transfers only on this disposable setup under coordinated test conditions. A playlist reorder can make an affected track checkpoint unavailable. Return consolidated results together with the playback and thermal checks in the overnight handoff. [Overnight integration handoff](OVERNIGHT-HANDOFF.md)
4. After the disposable setup passes, separately authorize each production card or handheld. Preserve the clean factory image, its checksums, original cards, protected backups and recovery instructions.
