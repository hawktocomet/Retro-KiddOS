# Retro Pixel Pocket Hardware Service Migration

**Status:** Transitional hardware service deployed and reboot-verified on the blue Retro Pixel Pocket (the device)
**Date:** 2026-11-20
**Scope:** Replace the proprietary `retropixel-server` runtime with a project-built ARM64 hardware service. This device-specific implementation is a candidate for future Foundation ownership; it is not yet a portable Foundation service.

## Summary

The device now runs `/storage/.config/kiddos/retropixel-server --apply` as the transient systemd unit `kiddos-hardware.service`. This is a verified deployment on the blue device, not a claim that the service is already separated from KiddOS or portable across hardware. The replacement is launched by the writable `/storage/.config/custom_start.sh` boot hook. The read-only system partition and `/usr/bin/autostart.sh` were not modified.

The existing KiddOS UI startup logic in `custom_start.sh` was preserved. The hook starts the hardware service before checking whether the UI is already running, and avoids launching a duplicate UI instance.

## Source layout

- `main.cpp` — joystick event loop and brightness control
- `VolumeController.cpp/.hpp` — GPIO volume-button handling and ALSA mixer control
- `BrightnessPolicy.hpp` — brightness step/clamping policy
- `VolumePolicy.hpp` — logical volume and mixer conversion policy
- `BrightnessPolicy_test.cpp` — brightness policy tests
- `VolumePolicy_test.cpp` — volume policy and mixer conversion tests
- `Makefile` — reproducible native build and policy tests

## Build and test

Requires a C++17 compiler and GNU Make.

From the repository root:

```sh
make -C device/hardware-service
make -C device/hardware-service test
```

The default build creates `device/hardware-service/build/retropixel-server`. The test target builds and runs both policy test executables. `make clean` removes generated build output.

The default executable mode is **observe-only**. It reports proposed brightness and volume changes without writing them. Pass `--apply` only when intentionally controlling device hardware.

## Runtime behavior

The service:

- Reads joystick button events from `/dev/input/js0`.
- Adjusts brightness through `/sys/class/backlight/backlight/brightness`, in steps of 10, bounded from 1 through the lesser of the device maximum and 99.
- Reads volume buttons from GPIO 123 (up) and GPIO 116 (down), with four-sample input stabilization.
- Reads and writes ALSA mixer control `numid=3` using `/usr/bin/amixer -c 0`.
- Maps logical volume 0–100 to mixer values 119–237, in logical steps of 5.
- Handles SIGINT/SIGTERM and closes its open input descriptors on shutdown.
- Exports GPIOs 116 and 123 when they are not already exported; it does not unexport them at shutdown.

The service defaults to observe-only mode. The device boot hook explicitly supplies `--apply`.

## Intentional differences from the legacy daemon

The replacement intentionally **does not automatically suspend** after inactivity. Automatic suspend in the legacy daemon was disruptive during use and diagnosis.

The replacement also **does not force poweroff when battery capacity reaches 0%**. This avoids an abrupt shutdown based on a potentially inaccurate battery reading.

Battery capacity/status polling and the legacy low-battery LED behavior are not implemented in this replacement. The new service focuses on brightness, physical volume controls, and joystick input. Do not assume battery-management behavior was migrated.

## Device deployment record

Device: `the device`
Address used during deployment: `PRIVATE_DEVICE_ENDPOINT`

Installed executable:

`/storage/.config/kiddos/retropixel-server`

Boot hook:

`/storage/.config/custom_start.sh`

Systemd transient unit:

`kiddos-hardware.service`

The boot hook identifies the legacy process by its `/proc/<pid>/exe` target and sends it SIGTERM before starting the replacement. It verifies that the old process has stopped; if it remains, the replacement is not started. The new unit is launched with `Restart=always` and `RestartSec=2`.

The original daemon remains on the read-only system at `/usr/bin/retropixel-server` and was also backed up to:

`/storage/.config/retropixel-server.original`

The original custom startup hook was backed up to:

`/storage/.config/custom_start.sh.pre-hardware-migration`

These backups were retained for rollback. Neither the original daemon nor the original startup script was deleted.

## Validation performed

On the blue device:

- Confirmed the replacement executable is ARM64 and installed at the path above.
- Ran the service in observe-only mode and verified it could open the joystick, initialize the volume controller, and report brightness and mixer state without writing hardware settings.
- Tested physical brightness controls in apply mode; brightness changed in the expected 10-point steps and remained within bounds.
- Tested physical volume up/down; logical volume changed by 5 and the mixer values changed accordingly.
- Confirmed GPIO 116 and GPIO 123 could be read, and checked battery/LED state during migration.
- Rebooted and confirmed both `kiddos-hardware.service` and `kiddos-ui.service` were active.
- Confirmed the hardware service had zero systemd restarts after reboot.
- Checked `/proc` and found no running process whose executable was the legacy `/usr/bin/retropixel-server`.
- Confirmed the immutable `/usr/bin/autostart.sh` and read-only system partition were left untouched.

The device-side replacement binary SHA-256 at deployment:

`a1103d923b952f3a87e9aae54a0faee6f0c7ee8b6d98cd5af6d1e6d6fb565f04`

The original legacy binary SHA-256:

`efc547020d97787133bd4fbe1c0f80558bb7413e04206b71e5653a54873c8d3c`

## Rollback

Rollback is a device operation and should be performed deliberately.

1. Stop the replacement unit: `systemctl stop kiddos-hardware.service`.
2. Restore the saved startup hook: copy `/storage/.config/custom_start.sh.pre-hardware-migration` back to `/storage/.config/custom_start.sh`.
3. Reboot the device so the stock autostart path can launch the original daemon again.

The original daemon was not removed from `/usr/bin`. Do not delete the retained backups unless a later, separately verified cleanup is intended.

## Current deployment boundary

This migration was deployed and verified on the blue device only. A second device was not available for validation. The repository source and build are portable C++17, but GPIO numbering, mixer control IDs, input paths, and sysfs paths are hardware/firmware-specific and should be verified before deployment to another model or firmware.

## Music Pocket Mode integration

Phase 4.5B extends this same hardware service; it does not add another daemon
or change global logind configuration. While the existing `MUSIC_ACTIVE`
heartbeat lease is valid, the service locates `rk8xx_pwrkey` by evdev name and
claims its input descriptor with `EVIOCGRAB`. The descriptor is closed on
music exit, UI control-socket loss, session lease expiry, device disconnect,
or service shutdown, returning normal power-key handling to logind. A brief
press/release (under 1.5 seconds) toggles Pocket Mode. A hold of at least 1.5
seconds requests the currently observed logind power action, `systemctl
suspend`.

Pocket Mode powers the display down via
`/sys/class/backlight/backlight/bl_power=4`; while pocketed, the service does
not write the brightness sysfs attribute. Music inactivity dimming and parent
brightness-limit changes do not write hardware brightness while pocketed. On
restoration, the service writes the saved brightness after applying the
current parent maximum, then writes `bl_power=0`. During music, inactivity
dims to the minimum after 10 seconds and uses the same backlight power-off
after 15 seconds, locking face/D-pad/START/SELECT input. Ordinary controls do
not wake the display. A short power press restores the display and resets the
inactivity timer. Volume and L/R skipping remain available while pocketed;
the inward volume-rocker mute toggle and Home rocker exit are ignored while
pocketed. The Home gesture's pressed/pending state is cleared on lock and
ignored input is consumed until unlock. The UI also disables START+SELECT while
locked, drains its independent evdev chord queue, and discards the first poll
after unlock so a held or pending chord cannot exit music. Both exit mechanisms
remain available when unlocked.

For a nonzero gain adjustment while the shared playback path is already open,
the service writes and verifies only the parent-capped mixer value. It does
not close the ALSA output guard around active playback, avoiding an audible
dropout. Route activation, mute, zero-volume silence, and error recovery retain
the guarded sequence and fail-closed behavior.

Blue's physical off/on tests confirmed that the stock backlight driver's
`bl_power=4` control extinguishes the backlight when the Linux DTB assigns its
`vcc_bl` LDO1 supply to pwm-backlight. Initial repeated tests used the corrected
DTB with the experimental kernel. The owner subsequently passed all 18
Phase 4.5 physical checks on the original stock kernel with this corrected
DTB, confirming normal brightness and repeated backlight off/on behavior.
The DTB correction preserves logical brightness. The 2026-12-06 stock-kernel
boot check also found hardware/UI/ConnMan/SSH active, `/flash` read-only,
`/storage` writable, and `bl_power=0` with brightness and actual brightness at
50.

The service restores brightness and unblanks on orderly shutdown and at
startup, so the transient unit's restart after a crash clears a stale blanked
display. A lost UI socket ends interception immediately; an abrupt UI exit is
also bounded by the existing 20-second music heartbeat lease. Blue hardware
reports the `rk8xx_pwrkey` node, `KEY_POWER` capability, and
`HandlePowerKey=suspend`. The owner passed all 18 Phase 4.5 physical acceptance
checks on the original stock-kernel/corrected-DTB pairing, then passed the six
final pocket-lock checks. Volume changes do not gate active music for ordinary
nonzero adjustments; inward mute is suppressed while pocketed; Home and
START+SELECT exits are blocked until short-power unlock; fresh gestures work
after unlock, and queued/held locked gestures are consumed. These behaviors
are physically accepted, not only host-tested.

Blue deployment record for Phase 4.5B is in
[`PHASE4.5-HANDOFF.md`](PHASE4.5-HANDOFF.md), including the installed service
checksum and retained pre-deploy rollback copy.
