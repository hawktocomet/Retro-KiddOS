
## 2026-11-29 — Music inactivity dimming deployment fix

- Confirmed the hardware-service source already sets the backlight to `1`
  after 15 seconds of inactivity on the Now Playing screen.
- The handheld was running a stale hardware-service binary.
- Rebuilt with:
  `make -C device/hardware-service CXX=aarch64-linux-gnu-g++`
- Deployed with:
  `./device/working-ui/deploy-kiddos-ui.sh hardware-deploy`
- Verified the installed binary SHA-256:
  `d1f9493797456f0f0b3147f44da4f571b0876a4a61e56113aff083c70635b0cd`
- Device test passed: after 15 seconds idle, brightness drops to `1`;
  pressing any button restores brightness to `99`.
- Rollback backup retained on RPPBLUE:
  `/storage/.config/kiddos/retropixel-server.pre-deploy-20261129-153927`

This fixes and verifies the existing Now Playing inactivity dimming behavior.
It does not claim that inactivity dimming is implemented across every KiddOS
screen.
