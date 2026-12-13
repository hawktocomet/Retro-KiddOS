# Factory provisioning repair

> Historical record for the December 7 stock-resize image. Its 32 MiB
> STORAGE geometry and stock provisioning flow do not describe the current
> compact Factory image; see `README.md` and `OWNED-BOOT-ARCHITECTURE.md`.

## Confirmed findings and limits

The December 7 candidate passed builder validation, physical flashing, and a
full byte-for-byte read-back. Physical boot then showed that the initialized
STORAGE filesystem could contain empty or truncated files even though the
image's packaged SYSTEM payload validated. Manual restoration of 560 stock
files proven to have nonempty source content, including the 240,312-byte
Cabin-Bold font, restored normal KiddOS boot. EXT4 verification passed after
that repair.

Stock V1.1.3 `userconfig.service` is wanted by `sysinit.target` and invokes
`/usr/bin/userconfig-setup`. That script uses `rsync -a --ignore-existing`,
then publishes `/storage/.configured` without checking the rsync result. A
later run skips existing partial files and the marker suppresses retries. This
is a confirmed recovery flaw. The captured rsync errors mention missing
remappings and a destination conflict; they do not prove that those errors
caused the 560 truncated files. Interrupted writes, forced power-offs,
initialization ordering, and stock provisioning remain separate hypotheses.
No SD hardware fault is established by the available evidence.

`fs-resize.service` runs the stock resize script as a late `Type=idle` unit.
When the resize marker exists, that script removes it, unmounts STORAGE,
resizes the partition and filesystem, creates GAMES, and reboots. The seed
service therefore waits for both an absent resize marker and a mounted
`/storage/roms`; marker removal alone is not treated as resize completion.
`kiddos-storage-seed.service` now explicitly requires and follows
`userconfig.service`, and it remains before the hardware service and early
launcher. This prevents KiddOS seeding and startup from racing stock config
copy. The December 7 reliability candidate adds a factory drop-in that changes
`fs-resize.service` to waited `Type=oneshot` and sets a volatile startup gate
before the stock script. `userconfig.service` and KiddOS seeding are ordered
after resize; the seed and all KiddOS startup units skip the resize boot while
the gate exists. The gate clears on the stock reboot and does not cause a later
ordinary boot to provision or reboot again. Wireless module selection still
occurs earlier in boot: a root-level bootstrap token preserves stock wireless
on the resize boot and stages the validated Aircrack module for selection on
the following boot. The health timer remains ordered after the seed job and
the health script defers unless the inventory-bound completion marker is
valid.

## Architecture selected

STORAGE is only 32 MiB in the shipped image and grows during stock first boot.
Prepopulating the final runtime filesystem in the image would require changing
that partition geometry and bypassing the established resize/GAMES flow. The
repair keeps the existing partition table, stock resize, device-local machine
ID and host-key generation, and accepted UI/hardware binaries.

The stock initializer now uses rsync's staged update mode, checks the copy and
splash operations, and writes `.configured` atomically only after success. A
failed run leaves the marker absent so the next boot retries. The KiddOS
initializer applies a build-generated inventory after stock setup and resize.
Release-owned executables, font, UI assets, and service files are atomically
repaired by size and SHA-256. Catalog and preference files are validated in
their product formats: valid user selections survive; invalid or partially
written files are replaced from clean defaults. Other existing user files are
kept, including intentionally empty files. The marker is versioned and bound
to the inventory hash, and is written only after every inventory target passes
verification.

Factory defaults include a media-free `slots.conf` with 16 empty entries, the
accepted empty V5 `experience.conf`, and `wifi-enabled=0`. Wireless recovery
does not interpret incomplete application provisioning as a driver fault and
accepts the factory-disabled Wi-Fi state once core services are healthy.

## Regression coverage

`tests/factory-provisioning-test.py` invokes the actual patched stock script
and packaged seeder against scratch filesystems. It checks the entire runtime
inventory, source and destination hashes, default catalog formats, flat UI
asset layout, font size, missing/zero/partial mandatory files, invalid
completion markers, interrupted and failed copies, repeated initialization,
user-setting preservation, gamepad mapping preservation, resize gating,
systemd ordering, ConnMan state matching, provisioning-time health deferral,
and disabled Wi-Fi policy. `systemd-analyze verify` checks the assembled stock
and KiddOS units without starting them.

The factory diagnostics test also exercises bounded persistent logs,
credential filtering, systemd failures and pending jobs, failed resize-reboot
gating, volatile-gate reset, and wireless state bootstrap across the stock
resize reboot.

These are host simulations and image-structure checks. They do not replace a
physical first boot, resize, cold boot, Wi-Fi, display, or gameplay acceptance.
The original cause of the prior truncation remains unproven until additional
evidence identifies it.

## Guarded physical flashing after owner review

Never run this command on Blue, Purple, Green, or a production card. Once the
owner selects the disposable 8 GB acceptance card, replace the two device
identity placeholders with the independently verified Linux USB by-id path
and reader serial. The guard validates both against live `lsblk` state before
opening a raw device handle, writes the compact image, and verifies every
written byte by read-back:

```sh
python3 tools/release-image/flash-test-card-linux.py \
  build/factory-release/20261207-provisioning-repair/kiddos-christmas-2026.img \
  IMAGE_SHA256 \
  /dev/disk/by-id/usb-VERIFIED_DISPOSABLE_READER \
  VERIFIED_READER_SERIAL
```

No physical card was written during this repair assignment.
