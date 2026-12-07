# Personal Christmas factory image integration

## Current December 7 first-boot reliability candidate

The 4c candidate completed read-back and provisioning, then stopped at the
second boot logo. The next boot of that initialized card succeeded without
application-file repair, including Aircrack health. This confirms the stored
runtime inventory was usable but does not identify which service or startup
transition blocked the earlier boot.

The disposable card was independently identified on Arch as `/dev/mmcblk0`
with capacity 7,948,206,080 bytes. Direct read-only file capture was unavailable:
the desktop had FAT32 and exFAT mounted read-write, `sudo -n` required a
password, and STORAGE was not readable by the current user. No card files were
read or changed. The owner-supplied timeline and the access limitation are
recorded in the ignored
[`FIELD-EVIDENCE.md`](../../build/factory-diagnostics/20261207-firstboot-reliability/FIELD-EVIDENCE.md).

The source review found a plausible startup race, not a physically confirmed
cause. The seed service did not wait for `fs-resize.service`, and stock resize
used `Type=idle`, which systemd considers started as soon as its process is
launched. An `After=` edge by itself therefore did not wait for resize to finish
or for its forced reboot request. Stock `userconfig` also could create
`/storage/.config` while resize was checking whether first-boot initialization
had already happened.

Commit `f73a778` hardens that transition without adding a reboot. The factory
image changes resize to a waited oneshot, publishes a volatile `/run` gate
before the stock script runs, orders stock `userconfig` and KiddOS seeding after
resize, and suppresses KiddOS services for the resize boot. The next boot clears
the gate, selects the Aircrack overlay before the native overlay merge, seeds
and verifies the runtime inventory, then starts hardware, Wi-Fi policy and
KiddOS. The wireless bootstrap writes only a root-level token during resize so
it does not create `/storage/.config` before stock expansion. No credentials or
owner media are injected.

Every image automatically keeps bounded diagnostics at
`/storage/.kiddos-diagnostics/factory-boot.log`: three 256 KiB log files, with
0600 file permissions, plus a 128 KiB cap on the early-launcher log. The
systemd sampler starts during `sysinit`, records changed failed units, pending
jobs and relevant unit states every 20 seconds for at most 35 minutes, and
captures resize, stock `userconfig`, provisioning, wireless, hardware, Wi-Fi
policy, early-launcher and UI transitions. Credential-shaped values are
redacted.

Native Arch tests passed for fresh provisioning, successful transition,
interrupted-seed recovery, failed reboot-request gating, reboot-loop prevention,
ordinary cold boot, disabled Wi-Fi defaults, wireless bootstrap/health
continuity, persistent diagnostics, and systemd dependency validation. The
factory audit tests (6), Wi-Fi policy/startup tests, gamepad profile seeder and
RetroArch input regression also passed. Final packaged tests and image
structure, FAT32, ext4, SquashFS, Aircrack provenance, payload and gzip checks
passed. `systemd-analyze verify` reported two stock warnings (the existing
`sixaxis@.service` alias name and the legacy `systemd-timesyncd` `!!` modifier)
and no KiddOS unit errors.

| Artifact | Size | SHA-256 |
| --- | ---: | --- |
| `kiddos-christmas-2026.img` | 2,197,815,296 bytes | `56de800972cb59ffba550bf038ae23c1c3e969fab04b0219f18ede162226c141` |
| `kiddos-christmas-2026.img.gz` | 1,942,087,331 bytes | `ffdfdb5c17c2dce027faedee29c5e26c9bb573536c74d02b18dad914aa36f376` |

Artifacts and validation reports are in
`build/factory-release/20261207-firstboot-reliability/`. `device_bootability`
remains `not_tested`. The new image has not been flashed and has no physical
acceptance. The owner’s remaining checks are to verify and flash this image to
the designated disposable card, allow the resize reboot to finish after one
power-on, confirm KiddOS Home, perform a normal shutdown/cold boot, and repeat a
fresh installation. If the stock reboot request itself fails, the `/run` gate
keeps KiddOS from starting over incomplete storage and diagnostics record the
failure; a later power cycle clears the gate and permits recovery.

The Linux flash command for this current candidate is:

```sh
python3 tools/release-image/flash-test-card-linux.py \
  build/factory-release/20261207-firstboot-reliability/kiddos-christmas-2026.img \
  56de800972cb59ffba550bf038ae23c1c3e969fab04b0219f18ede162226c141 \
  /dev/disk/by-id/usb-VERIFIED_DISPOSABLE_READER VERIFIED_READER_SERIAL
```

Replace the reader placeholders only after independently verifying the
designated disposable card. Never target Blue, Purple, Green, or a production
card.

## Previous December 7 provisioning-repair candidate

The prior image passed construction and byte-for-byte flash readback but did
not reach KiddOS Home. After a manual repair of the disposable card, KiddOS
booted successfully. This establishes a provisioning defect in that candidate;
the exact cause of the 560 truncated stock files remains unproven. Interrupted
writes, forced power-offs, initialization sequencing, and the stock
`userconfig-setup` marker behavior remain distinct hypotheses. No SD hardware
fault is established.

That repair was committed on `factory/christmas-final` as `436dc6e`
(`Repair factory first-boot provisioning`). It hardens stock config copying,
then runs an inventory-bound, atomic KiddOS seed only after resize, GAMES
mount, and stock userconfig completion. It validates mandatory runtime
content, repairs missing/zero/partial release-owned files, preserves valid
user settings and intentionally empty unrelated files, and publishes the
completion marker only after verification. The factory defaults are a valid
media-free 16-slot catalog, empty V5 experience config, and Wi-Fi disabled.
Wireless health defers while provisioning is incomplete.

The native Arch build completed at
`build/factory-release/20261207-provisioning-repair/`:

| Artifact | Size | SHA-256 |
| --- | ---: | --- |
| `kiddos-christmas-2026.img` | 2,197,815,296 bytes | `4c0b640426c929f9199ce9a5a1094045180b3dd5a5ff72968d1e6101ddf93be1` |
| `kiddos-christmas-2026.img.gz` | 1,942,090,290 bytes | `aee8764f45d5f364e301ffcc773b8e9c41fe35816fafcacccaf7816cca2198fc` |

`SHA256SUMS` verified. The manifest records the stock kernel and accepted
DTB/UI/hardware hashes, a 46-file runtime inventory, the 240,312-byte
Cabin-Bold font hash, no injected user media or Wi-Fi credentials, and
`device_bootability=not_tested`. FAT32, fresh ext4 STORAGE, MBR geometry,
SquashFS and packaged inventory checks passed. The production seeder and
patched stock initializer passed the simulated initialized-runtime tests;
these results do not constitute a physical boot or first-boot resize test.
The new image has not been flashed. Retain it and all prior evidence.

The guarded Linux flash command recorded for that earlier candidate is
historical. Use the current candidate command above for owner-controlled
testing:

```sh
python3 tools/release-image/flash-test-card-linux.py \
  build/factory-release/20261207-provisioning-repair/kiddos-christmas-2026.img \
  4c0b640426c929f9199ce9a5a1094045180b3dd5a5ff72968d1e6101ddf93be1 \
  /dev/disk/by-id/usb-VERIFIED_DISPOSABLE_READER VERIFIED_READER_SERIAL
```

The reader path and serial are identity placeholders and must be replaced only
after independently checking the designated disposable card. Never target
Blue, Purple, Green, or a production card. Physical boot, resize, normal cold
boot, display/control, default offline Wi-Fi, and gameplay acceptance remain
pending.

## December 7 physical boot failure

The owner flashed the original factory candidate and verified all 2,197,815,296 bytes against its SHA-256. Blue displayed a static boot logo and never reached KiddOS Home. Blue's original working card was preserved. The disposable card was returned to Windows and received no diagnostic writes.

Read-only inspection found the original FAT32 boot partition, expanded Linux STORAGE at byte 2,164,260,864 with length 1,056,965,120, and a new GAMES exFAT partition at byte 3,238,002,688 with length 4,710,203,392. Both accepted binaries were present in GAMES and hash-matched. The kernel and accepted Linux DTB also hash-matched. Linux reached partition expansion and media seeding, so a stalled splash alone cannot be used to place the failure in the bootloader.

The readable boot and GAMES files, hashes, partition report and copy logs are saved in build/factory-diagnostics/20261207-postboot. FAT capture copied all 16 files. GAMES capture retained 815 files and Windows reported ERROR 1392 for 193 entries. That observation is distinct from the full boot diagnosis. Keep the card out of the handheld and leave filesystem repair disabled while recovering evidence.

The original factory image introduced a Bash syntax failure. The builder replaced the sole command inside a stock audio-policy conditional with a comment. The extracted factory autostart failed bash -n at line 253, before vendor frontend selection. The correction retains a shell no-op in the branch and checks both transformed scripts before packaging SYSTEM.

The verified 7,948,206,080-byte card capture exposed the direct KiddOS blocker. STORAGE contained two seed start messages, no seed completion marker, and no early-launch log. The partial seed had copied the wireless helper scripts and stopped before copying the overlay. The seeder required a wireless payload directory under storage even though the builder packages it at the payload root. The corrected seeder copies the actual directory, allowing the completion marker and dependent services to proceed.

### Read-only evidence capture

The current Windows token cannot open the raw disk. In a fresh **Administrator PowerShell**, run the following to capture the entire failed-boot card onto the workstation. It checks the reader fingerprint, post-boot geometry, capacity, USB and system flags, opens the device with read access, and records a SHA-256 receipt after verifying the saved file.

```powershell
Set-Location 'C:\Users\Hawk\source\Retro-KiddOS'
& .\tools\release-image\capture-test-card-windows.ps1 `
    -OutputDirectory '.\build\factory-diagnostics\20261207-postboot' `
    -ReaderIdentitySha256 (Get-Content '.\build\factory-diagnostics\20261207-postboot\card-reader.sha256')
```

Leave the card untouched after capture. The next analysis checks the persisted seed and early-launch logs from STORAGE on the copy.

### Corrected test candidate

The rebuilt image is in build/factory-release/20261207-bootfix. Both image checksums passed after export, and the startup scripts extracted from the rebuilt SYSTEM passed Bash syntax checks. The raw image remains 2,197,815,296 bytes. Its SHA-256 is 504573a511848d60280ebd07a8959b8e957d98eec50d7f52f967d520332851dc.

After the read-only capture and targeted log review, use a fresh **Administrator PowerShell**. The recovery writer verifies the saved whole-card image against its receipt, matches the expanded card and locks both mounted volumes before writing.

```powershell
Set-Location 'C:\Users\Hawk\source\Retro-KiddOS'
$evidence = '.\build\factory-diagnostics\20261207-postboot'
$flash = @{
    Image = '.\build\factory-release\20261207-bootfix\kiddos-christmas-2026.img'
    ImageSha256 = '504573a511848d60280ebd07a8959b8e957d98eec50d7f52f967d520332851dc'
    DiskIdentitySha256 = (Get-Content "$evidence\postboot-card-binding.sha256")
    RecoveryEvidence = $evidence
}
& .\tools\release-image\flash-test-card-windows.ps1 @flash
```

After PASS and flash-readback.json, safely eject the card and perform only the clean first-boot test.

## Original December 7 candidate and flash history

The WSL build completed using the exact accepted binaries, DTB, wireless module and pinned stock image. The 2,197,815,296-byte raw image fits the 7,948,206,080-byte disposable card with 5,750,390,784 bytes to spare. FAT32, ext4, MBR geometry, pre-partition boot bytes, boot files, protected SquashFS modes, embedded payload hashes, seed inventory and gzip round-trip verification passed. The seed inventory contains factory defaults and accepted runtime assets. The empty STORAGE partition retains only the first-boot resize marker and lost+found.

Artifacts are in build/factory-release/20261207, including the raw and gzip images, SHA256SUMS, manifest.txt, filesystem-validation.txt, image-content-audit.txt, seed-payload-inventory.txt and the build log. The manifest identifies source commit 7211d3d and the exact accepted component hashes. The two earlier output directories are failed builds. The final run resolved FAT filename case handling and validated SquashFS ownership by numeric ID.

| Artifact | SHA-256 |
| --- | --- |
| kiddos-christmas-2026.img | a6cef82801b1a0412a4f0541ec86d84507c102f5ee9597a2f031cb9771b3847f |
| kiddos-christmas-2026.img.gz | ba9031f6c68640a451f7d834d5dd20c7d829241268cef521b0e507f1d773c228 |

Read-only preflight initially matched the image and disposable card, and rejected a deliberately wrong binding before opening a raw handle. The owner subsequently used the command below for the first flash. The command is retained as a record of that attempt.

```powershell
Set-Location 'C:\Users\Hawk\source\Retro-KiddOS'
& .\tools\release-image\flash-test-card-windows.ps1 `
    -Image '.\build\factory-release\20261207\kiddos-christmas-2026.img' `
    -ImageSha256 'a6cef82801b1a0412a4f0541ec86d84507c102f5ee9597a2f031cb9771b3847f' `
    -DiskIdentitySha256 (Get-Content '.\build\factory-inputs\card-binding.sha256')
```

The original flash and read-back passed. This image failed the clean first-boot gate.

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
