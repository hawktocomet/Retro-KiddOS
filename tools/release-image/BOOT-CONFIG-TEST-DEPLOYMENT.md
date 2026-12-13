# Targeted `nosplash` test deployment and rollback

This test changes only the selected extlinux APPEND line. It is for a
disposable test card after independently confirming the card identity. Do not
use the known-good physical installation. No commands below were run during
this change.

From the repository root, install the prepared one-line variant:

```sh
sudo mkdir -p /mnt/kiddos-boot-test
sudo mount -t vfat -o rw /dev/disk/by-uuid/1212-3801 /mnt/kiddos-boot-test
test "$(findmnt -n -o UUID --target /mnt/kiddos-boot-test)" = 1212-3801
CONF=/mnt/kiddos-boot-test/extlinux/rk3326-rppocket_v6_0-linux.dtb.conf
ORIGINAL="$PWD/tools/release-image/tests/fixtures/rk3326-rppocket_v6_0-linux.dtb.stock.conf"
TESTCONF="$PWD/tools/release-image/tests/fixtures/rk3326-rppocket_v6_0-linux.dtb.nosplash.conf"
cmp -s "$CONF" "$ORIGINAL"
sudo cp "$TESTCONF" "$CONF"
sudo sync
sudo cmp "$CONF" "$TESTCONF"
sudo umount /mnt/kiddos-boot-test
```

Rollback on that same disposable card:

```sh
sudo mount -t vfat -o rw /dev/disk/by-uuid/1212-3801 /mnt/kiddos-boot-test
test "$(findmnt -n -o UUID --target /mnt/kiddos-boot-test)" = 1212-3801
CONF=/mnt/kiddos-boot-test/extlinux/rk3326-rppocket_v6_0-linux.dtb.conf
ORIGINAL="$PWD/tools/release-image/tests/fixtures/rk3326-rppocket_v6_0-linux.dtb.stock.conf"
sudo cp "$ORIGINAL" "$CONF"
sudo sync
sudo cmp "$CONF" "$ORIGINAL"
sudo umount /mnt/kiddos-boot-test
```

The first `cmp` prevents applying the test to a different boot configuration.
The changed file is exactly the stock APPEND line plus `nosplash`; KERNEL,
DTB, SYSTEM, STORAGE, GAMES, and the custom FAT logo are untouched. The
wireless recorder and EXT4 feature changes are factory-builder inputs in
immutable SYSTEM and newly formatted STORAGE respectively; they require
assembled filesystem artifacts and are not live-patched into the accepted
installation.
