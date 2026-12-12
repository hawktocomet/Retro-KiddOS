# KiddOS-owned factory image

`build.sh` assembles a fully initialized three-partition image offline from the pinned AmberELEC-derived platform inputs and the accepted KiddOS binaries. The active boot target is `kiddos.target`; stock resize, bulk configuration installation, and AmberELEC frontend startup are removed from the generated SYSTEM.

The factory geometry targets the physically verified 7,948,206,080-byte card. The build retains proven U-Boot, the pinned stock KERNEL byte-for-byte, the accepted device tree, libraries and emulator support, while KiddOS owns the active systemd startup sequence. The selected extlinux APPEND line adds the initramfs-supported `nosplash` argument; the U-Boot FAT logo remains custom and no initramfs repacking occurs. STORAGE uses the stock checker-compatible EXT4 feature set, excluding `orphan_file`, `64bit`, and `metadata_csum_seed` while retaining normal filesystem checks.

## Build

Inputs are pinned and hash-checked by `build-owned-boot.py`. Defaults use the provided factory input directory, stock V1.1.3 image and accepted UI/hardware artifacts. Required host tools include SquashFS 4.7.5, mtools, ext/FAT/exFAT filesystem tools, `fakeroot`, ImageMagick, systemd-analyze, UDisks and Python 3. Root is not required. All filesystem images are regular files; the physical SD card is never written.

```sh
tools/release-image/build.sh
```

The default output is `build/factory-release/20261207-kiddos-owned-boot/`. Pass another nonexistent output directory as the first argument to build elsewhere. The result contains the raw and gzip-compressed card images, SHA-256 sums, manifest, filesystem and runtime validation reports, boot dependency audit, architecture notes, branding variants and the offline diagnostic retrieval script.

The build is fixed-geometry and has no first-boot card expansion. It validates the assembled image, exact stock KERNEL bytes, the single `nosplash` command-line change, UUID references, full filesystem checks, EXT4 feature inventory, executable hashes, empty media catalogs, prebuilt configuration, unit ordering, systemd-time diagnostic fallback, and a complete compressed-image round trip. A successful host build does not establish physical bootability.

## Compact card provisioning

`create-compact-artifacts.py` accepts only the Factory image, component hashes,
release commit, and content-free status pinned in its source. It emits a
compact OS payload and a GAMES template; provisioning expands GAMES to the
whole target capacity. Run `provision-compact.py` without `--apply` first to
review the stable device identity, capacity, and detected existing signatures.
Existing card contents require the explicit `--allow-existing-signatures`
flag plus the exact `KIDDOS PROVISION <identity>` confirmation. The tool still
requires a whole-card `/dev/disk/by-id` path, matching MMC CID/serial, 512-byte
sectors, no mounted partitions, and a second identity check before opening the
device. It verifies image data and filesystems from read-back.

For native MMC readers the tool flushes block buffers and reports that the
owner may remove the card after completion; it does not call USB-only UDisks
power-off. USB targets still require UDisks power-off to succeed.

## Boot failure diagnostics

Early systemd diagnostics run independently of KiddOS Home, persist under `/storage/.kiddos-diagnostics`, and use `RETROPIXEL:/KIDDOS-DIAGNOSTICS/` if systemd starts while STORAGE is unavailable. The byte-identical stock initramfs has no persistent pre-systemd FAT fallback; if boot stops before systemd starts, only visible output and volatile kernel messages remain. Journal and diagnostic logs are bounded and credential-filtered.

Retrieve logs from an offline Arch system without mounting or repairing the card:

```sh
sudo tools/release-image/retrieve-boot-diagnostics.sh /dev/mmcblk0 "$HOME/kiddos-boot-evidence-20261207"
```

The script verifies the exact card capacity and boot/STORAGE identifiers before reading. Replace `/dev/mmcblk0` only with the whole-card path shown by `lsblk`. If STORAGE does not mount but systemd runs, the script retrieves the FAT fallback. A failure before the systemd diagnostic service starts has no persistent software log.

## Acceptance boundary

Host validation is complete only after the final assembled image passes. Physical flashing/read-back, one-power-on boot to KiddOS Home, normal shutdown, cold boot and a fresh installation remain owner acceptance checks. No physical SD operation or device boot is performed by the builder.
