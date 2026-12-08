# Native SD reader compatibility fix — December 8, 2026

## Hardware evidence and cause

The inserted card was inspected read-only through its native `/dev/mmcblk0`
device and stable `/dev/disk/by-id/mmc-<name>_<serial>` link. `lsblk` reports
`TRAN=mmc`, `RM=0`; sysfs reports type `SD`, a product name, a 128-bit CID, and
serial fields consistent with the stable link. The provisioner previously
rejected it because it treated `RM=1` as mandatory for all MMC devices.

The accepted baseline and compact artifact were not changed or rebuilt.

## Correction

- USB provisioning retains the existing `RM=1` requirement and stable WWN or
  serial identity.
- Native `mmc`/`sd` devices are accepted only when sysfs identifies card type
  `SD`, exposes a well-formed 128-bit CID and product name, and the CID serial
  agrees with sysfs serial, `lsblk` serial, and the exact `mmc-<name>_<serial>`
  by-id target. Conflicting WWN data, malformed/missing fields, eMMC (`type=MMC`),
  non-MMC devices, and ambiguous targets are rejected.
- Existing whole-disk, system ancestry, read-only, mounted partition, capacity,
  logical-sector, blank-signature, revalidation, and destructive-confirmation
  checks remain in place.
- Media Manager now applies the sysfs/CID/type/name/serial checks to native
  MMC discovery and includes the CID in its volume binding. Its `lsblk` query
  also requests the tree and partition `START` offsets needed by its existing
  layout checks; the live card probe exposed that omission.

## Tests and live read-only checks

- Desktop regression suite: 31 passed, 2 expected skips (Windows-only junction
  behavior and opt-in 4 GiB copy).
- Factory/provisioning suites: 24 passed; offline factory provisioning
  contract test passed.
- Focused coverage includes native SD with `RM=0`, embedded eMMC rejection,
  missing CID, mismatched lsblk/sysfs/CID or by-id identity, internal NVMe
  rejection, existing removable USB behavior, and Media Manager's CID-bound
  native SD discovery.
- The Media Manager Linux adapter enumerated the mounted GAMES partition at
  its current mount point with a CID-bound volume identity.
- Ran a dry run against the inserted card using its exact by-id link. The
  unique hardware serial/CID is omitted from this committed report; the
  command below uses a placeholder:

  ```sh
  python tools/release-image/provision-compact.py \
    --artifacts build/compact-release/20261208-candidate-v2 \
    --target /dev/disk/by-id/VERIFIED_NATIVE_SD_CARD
  ```

  Identity validation passed. It then rejected the target with
  `Every target partition must be writable and unmounted`, as expected because
  RETROPIXEL and GAMES are mounted. The command did not reach any write path.

No partition was unmounted, erased, formatted, or written. The compact bundle
was only read for checksum verification and was not modified. No factory image
build was run.

## Commit

The correction is on `media/arch-development-2026-12-08`; commit hash and push
status are recorded in the progress log after commit.
