# KiddOS-owned factory image

`build.sh` assembles a fully initialized three-partition image offline from the pinned AmberELEC-derived platform inputs and the accepted KiddOS binaries. The active boot target is `kiddos.target`; stock resize, bulk configuration installation, and AmberELEC frontend startup are removed from the generated SYSTEM.

The factory geometry targets the physically verified 7,948,206,080-byte card. The build retains the proven U-Boot, kernel executable, device trees, libraries and emulator support, while KiddOS owns the active systemd startup sequence. The appended initramfs is repacked only for persistent STORAGE-failure diagnostics and the native 640x480/720x720 KiddOS boot splash; the kernel executable prefix and U-Boot bytes are verified unchanged.

## Build

Inputs are pinned and hash-checked by `build-owned-boot.py`. Defaults use the provided factory input directory, stock V1.1.3 image and accepted UI/hardware artifacts. Required host tools include SquashFS 4.7.5, mtools, ext/FAT/exFAT filesystem tools, `fakeroot`, ImageMagick, systemd-analyze, UDisks and Python 3. Root is not required. All filesystem images are regular files; the physical SD card is never written.

```sh
tools/release-image/build.sh
```

The default output is `build/factory-release/20261207-kiddos-owned-boot/`. Pass another nonexistent output directory as the first argument to build elsewhere. The result contains the raw and gzip-compressed card images, SHA-256 sums, manifest, filesystem and runtime validation reports, boot dependency audit, architecture notes, branding variants and the offline diagnostic retrieval script.

The build is fixed-geometry and has no first-boot card expansion. It validates the assembled image, the boot files and UUID references, full filesystem checks, executable hashes, empty media catalogs, prebuilt configuration, unit ordering, diagnostic fallback, and a complete compressed-image round trip. A successful host build does not establish physical bootability.

## Boot failure diagnostics

Early systemd diagnostics run independently of KiddOS Home, persist under `/storage/.kiddos-diagnostics`, and use `RETROPIXEL:/KIDDOS-DIAGNOSTICS/` when STORAGE is unavailable. Initramfs saves a bounded startup/kernel record to the boot FAT before entering its existing STORAGE mount recovery console. Journal and diagnostic logs are bounded and credential-filtered.

Retrieve logs from an offline Arch system without mounting or repairing the card:

```sh
sudo tools/release-image/retrieve-boot-diagnostics.sh /dev/mmcblk0 "$HOME/kiddos-boot-evidence-20261207"
```

The script verifies the exact card capacity and boot/STORAGE identifiers before reading. Replace `/dev/mmcblk0` only with the whole-card path shown by `lsblk`. If STORAGE does not mount, the script still retrieves FAT fallback evidence. Full systemd journal history is unavailable when STORAGE could not mount; in that case the persistent evidence is the bounded initramfs/kernel record and any systemd snapshots saved to FAT.

## Acceptance boundary

Host validation is complete only after the final assembled image passes. Physical flashing/read-back, one-power-on boot to KiddOS Home, normal shutdown, cold boot and a fresh installation remain owner acceptance checks. No physical SD operation or device boot is performed by the builder.
