# Reused SD Card Provisioning Safety — December 8, 2026

## Change

The compact provisioner no longer treats a missing partition/filesystem
signature as evidence that the card contains zeroes. It writes the complete
compact OS component, including its zero-filled ranges. For GAMES it reads the
exFAT allocation bitmap and writes both boot regions, the full FAT, and every
allocated cluster, including zero bytes. It leaves unallocated GAMES clusters
alone; their prior contents do not affect filesystem metadata or live files.

Every required range is hashed from the real target after writing. Virtual
filesystem checks use read-back data from the target, with only unallocated
GAMES clusters omitted from the sparse check image. Production checks run
`fsck.fat -n`, `e2fsck -fn`, and `fsck.exfat -n` against the refreshed physical
partition nodes. The whole-disk descriptor is opened exclusively for writes,
closed before `blockdev --rereadpt`, and followed by a partition geometry and
mount-state check. The CLI reports safe removal only after `udisksctl
power-off` succeeds.

The final write-volume fields count host payload bytes submitted by the
provisioner, including zero bytes. They do not measure card-controller NAND
write amplification, which is not observable from the host. Dry runs no longer
reuse the artifact bundle's older zero-skip estimate.

## Virtual validation

The 8, 16, 32, and 64 GB cases used assignment-owned regular files under
`build/compact-test`. Each target's first 7,948,206,080 bytes were prefilled
with deterministic `0xA5` data; its final sector was then set to a `0x5A`
sentinel. All four cases passed read-back verification, partition geometry,
runtime-file inventory, and FAT32/EXT4/exFAT integrity checks. The final-sector
sentinel survived each run. All virtual targets were removed after testing.

| Capacity | Compact OS bytes | Required GAMES ranges | Final MBR | Total host payload |
| ---: | ---: | ---: | ---: | ---: |
| 7,948,206,080 | 3,238,002,688 | 12,739,072 | 512 | 3,250,742,272 |
| 16,000,000,000 | 3,238,002,688 | 12,984,832 | 512 | 3,250,988,032 |
| 32,000,000,000 | 3,238,002,688 | 13,473,280 | 512 | 3,251,476,480 |
| 64,000,000,000 | 3,238,002,688 | 14,449,664 | 512 | 3,252,452,864 |

The counts describe the bytes submitted to the host block layer, not the
physical NAND writes inside the card. The compact artifact bundle was not
rebuilt or changed; all three recorded artifact checksums still pass.

## Regression results

- Compact provision safety tests: 13 passed, 1 opt-in matrix test skipped in the
  ordinary run. The prefilled 8/16/32/64 GB matrix was run separately and passed.
- Prefilled 8/16/32/64 GB virtual provisioning matrix: passed.
- Artifact policy, factory audit, build safety, factory provisioning, and boot
  diagnostics suites: passed.
- Arch Media Manager suite: 31 passed, 6 expected skips.
- `py_compile` and `git diff --check`: passed.

The user's previously reported native-card dry run was not repeated. No command
in this change wrote, erased, unmounted, formatted, or discarded the inserted
physical SD card.

## Owner physical provisioning commands

Run from the repository root. First confirm the displayed target identity and
capacity, and ensure its partitions remain unmounted. This dry run is
read-only:

```sh
python tools/release-image/provision-compact.py \
  --artifacts build/compact-release/20261208-candidate-v2 \
  --target /dev/disk/by-id/mmc-SU08G_0x237f9ad1
```

After reviewing that result, this explicit command provisions the selected
disposable card. It has not been run during this engineering task:

```sh
sudo env KIDDOS_EXFAT_RESIZE="$PWD/build/phase4-deps/exfat-resize-build/exfat-resize" \
  build/phase5-arch/venv/bin/python tools/release-image/provision-compact.py \
  --artifacts build/compact-release/20261208-candidate-v2 \
  --target /dev/disk/by-id/mmc-SU08G_0x237f9ad1 \
  --confirmation 'KIDDOS PROVISION mmc-SU08G_0x237f9ad1' --apply
```

Do not remove the card until the command reports success. If provisioning or a
filesystem check fails, keep it out of the handheld and inspect the retained
`build/kiddos-scratch/failed-*` log. If UDisks cannot power the reader off, the
command will fail instead of claiming safe removal; use the operating system's
device-eject control after verifying the card is no longer busy.
