# KiddOS wireless selection and recovery

## Compatibility and provenance

The selected module is the tested Aircrack-ng RTL8188EUS `8188eu.ko` v5.3.9
artifact. It is pinned to Linux `4.4.189`, `SMP mod_unload aarch64`, module
version `v5.3.9_28540.20180627`, srcversion `533BB7E5866E52F63B9ACCB`, and
SHA-256
`2c151d52a9cf120653cdd04e58cacaa497f5ce0c12cda22714771f4948d136cf`.
Builds reject a different kernel, module version, srcversion, vermagic, or
checksum. The base stock module and firmware remain in the immutable SYSTEM
image; the candidate is installed under `/storage/.config/rpp-wireless-persist/overlays/aircrack/`.

The source investigation and runtime validation reports remain preserved in
the external RetroPixel kernel and driver-testing archives. The candidate
artifact is supplied as an explicit build input from the validated driver-test
archive. This is runtime-validated binary provenance, not a reproducible
kernel-module source build: the exact stock `.config`, generated headers and
`Module.symvers` are not present.

## Boot selection

The image packages a selector required by stock `kernel-overlays.service`.
It runs before the native overlay merge and chooses at most one overlay for
that boot. A separate consumer records the applied selection after KiddOS
target activation. KiddOS never unloads or replaces a live wireless module.
The initial vendor storage-resize boot remains on stock; seeding arms
`desired=aircrack` for the next boot.

The boot guard still syncs its attempt and newly generated selector before
overlay merge. The consumer's log and move into `consumed/` are diagnostic
bookkeeping; the selector is regenerated on every boot and stale selectors
are removed by the guard. It runs after KiddOS target activation with a
five-second bound, outside the Home and module/udev startup path. Health,
unclean-failure fallback, and orderly clean shutdown durability syncs remain
in place.

The health timer checks driver version/hash/path, USB binding, `wlan0` and
`p2p0`, SSH, ConnMan, and KiddOS UI/hardware services. Three consecutive core
failures disarm the candidate and request a reboot to stock. A disconnected
Wi-Fi service gets 20 minutes to associate, followed by six 30-second checks;
once Wi-Fi has remained online for two minutes, a later short AP drop does not
invalidate that boot's health token. These thresholds are copied from the
validated protection mechanism. The health check uses a generic ConnMan online
Wi-Fi service match and contains no home SSID.

An unclean reboot before the candidate boot is marked healthy and clean
disarms the candidate on the next start. Orderly shutdown records `clean` only
for a boot that passed health.

## Manual status and rollback

From a local shell or SSH, status does not change the module:

```sh
/bin/sh /storage/.config/rpp-wireless-persist/device-control.sh status
```

To select the stock module on the next boot:

```sh
/bin/sh /storage/.config/rpp-wireless-persist/device-control.sh rollback
/usr/bin/systemctl reboot
```

Rollback only removes the persistent desired mode and one-boot selector. It
does not unload the currently running module. If SSH is unavailable but the
device boots, use its local shell. As a last resort, mount only the writable
storage partition on another Linux system and remove
`/storage/.config/rpp-wireless-persist/desired` and
`/storage/.cache/kernel-overlays/rpp-wireless-persist.conf`; boot again to use
stock. Do not edit `/flash`, replace the kernel, or modify partitions for this
recovery.

The automatic failure path does request a reboot after its bounded health
threshold. That occurs only on an Aircrack-selected boot. No driver unload,
runtime replacement, network technology toggle, or SSID-specific test is used.
