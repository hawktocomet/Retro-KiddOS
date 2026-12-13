# Gameplay Wi-Fi interruptions during display handoff

Date: 2026-12-10
Device: Blue only

## Finding

The repeated Wi-Fi loss is strongly associated with the panel driver's display
power-down sequence. Owner-collected evidence records 32 USB adapter
disconnections without a reboot and reports that the 20 latest were each
immediately preceded by `panel_simple_unprepare`. Read-only inspection of
Blue confirmed that the running panel callbacks toggle the 5 V enable and
that the RTL8188EUS device disconnects and re-enumerates at the same time as
panel teardown.

The probable chain is:

1. KiddOS destroys its SDL window and calls `SDL_Quit()` before launching a
   separate full-screen game or video process.
2. The direct-display client relinquishes or replaces the active DRM/KMS
   mode. The panel is disabled and unprepared, then prepared again when the
   next display client takes over.
3. In this board's vendor panel driver, disable/unprepare also deassert GPIO
   115 (`vcc5v_en_gpio`). The kernel immediately logs a USB disconnect for
   the RTL8188EUS adapter on USB bus 1.
4. The adapter re-enumerates and ConnMan reconnects when Wi-Fi remains enabled.

Confidence is high that the panel teardown sequence and adapter disconnect
are coupled. The exact electrical net connecting GPIO 115 to USB VBUS still
needs a board schematic or bench power-rail trace; source and timing strongly
suggest a shared 5 V supply but do not substitute for that trace.

## Blue and kernel evidence

- Blue remained on Linux `4.4.189 #3 SMP Tue Dec 2 10:42:52 CST 2025`, GCC
  13.2.0, with the same build identity as the stock kernel. Its read-only
  `/flash/KERNEL` checksum is
  `3d93a7e8a2bd3e5b5a378ec8e0fcb841a85e9af1f95f62307bf41dc6629329be`.
  The live Linux DTB checksum is
  `72a9e2edb56ddf5f1fb9d96c67278597683b1a5944fbdfa9462f0c3cfd1bd782`.
- The preserved kernel build investigation identifies source revision
  `rtosmos/rk3326_linux` commit
  `6095faa02fa1b245a83c30d7a4097f8f354ddc32`; this matches the HEAD of
  `~/RetroPixel-Kernel-Investigation/sources/rk3326-linux-4.4.189`. The known
  stock kernel's embedded build string and panel GPIO log strings match Blue.
  The local kernel checkout has unrelated edits in the DTS Makefile and GCC
  wrapper plus an untracked board DTS; `panel-simple.c` itself is clean. The
  source revision is therefore consistent with the running stock build record,
  but this checkout is not a pristine reproduction tree.
  The earlier source/build comparison is recorded in the separate December 6
  backlight investigation retained in the original release worktree.
  Blue does not expose `/proc/config.gz`, and the current kernel checkout's
  `builds/kernel-vendor-4.4.189` directory is empty; therefore the exact
  running `.config` was not read from Blue during this inspection.
- Blue's live device tree identifies `rockchip,rk3326-rg351mp-linux`. The USB
  adapter is Realtek `0bda:8179`, on
  `/sys/devices/platform/ff300000.usb/usb1/1-1`, loaded by Aircrack `8188eu`
  `v5.3.9_28540.20180627` (`srcversion 533BB7E5866E52F63B9ACCB`). Its USB
  `power/control` is `on`, so the reported `autosuspend_delay_ms=2000` does
  not mean autosuspend is active.
- A representative kernel sequence at 16:34:52 UTC was:

  ```text
  panel_simple_disable ...
  panel_simple_unprepare ...
  usb 1-1: USB disconnect, device number 32
  panel_simple_prepare ...
  usb 1-1: new high-speed USB device number 33 using dwc2
  ```

  `panel_simple_disable()` itself turns the 5 V GPIO off after a 200 ms delay;
  `panel_simple_unprepare()` writes it low again. Thus the rail transition may
  begin in `disable` before the logged `unprepare` message.

## Display handoff path

`Application::run()` calls `closeUI()` before launching RetroArch, movies, or
TV. [`closeUI()`](../../device/working-ui/ui/UI.cpp#L719)
destroys the SDL window and calls `SDL_Quit()`. After the child exits, the
application loop calls `openUI()` and creates the display again.

Movie and TV MPV are launched full-screen with `--vo=sdl` in
[`MpvLaunchArguments.hpp`](../../device/working-ui/services/MpvLaunchArguments.hpp#L11).
Blue's SDL library contains its KMSDRM backend, and MPV 0.35.0 reports SDL as
an available video output. RetroArch is configured `video_driver = "gl"` and
full-screen. Its exit and KiddOS's subsequent SDL reopen produce the same
panel disable/prepare boundary. Music is different: its MPV process is
audio-only and KiddOS retains its SDL UI, so ordinary music playback does not
use this video-client handoff.

The board DTS binds the display to the `elida,kd35t133` panel on the DW MIPI
DSI output. The matching DSI encoder's disable callback explicitly calls
`drm_panel_disable()`, turns off the DSI host, then calls
`drm_panel_unprepare()`; its enable callback calls panel prepare and enable.
When a display client releases the active KMS pipeline during handoff, the
kernel therefore runs the complete panel lifecycle. This explains why the
panel GPIO sequence repeats; it is not caused by a KiddOS Wi-Fi reset. The
matching vendor source tree is the owner's local
`~/RetroPixel-Kernel-Investigation/sources/rk3326-linux-4.4.189` checkout;
the relevant encoder callback is in
`drivers/gpu/drm/rockchip/dw-mipi-dsi.c` and the panel node is in
`arch/arm64/boot/dts/rockchip/rk3326-rppocket_v6_0-linux.dts`.

The display teardown is expected with the current separate direct-display
clients. Removing `SDL_Quit()` is not a safe narrow mitigation: it would keep
KiddOS's DRM/SDL resources alive while RetroArch or MPV attempts to own the
same display, risking failed launches or competing scanout. Avoiding this
handoff reliably would require a persistent display broker/compositor or
in-process rendering for the game/video clients, both too broad for Christmas
stabilization.

## GPIO, USB and amplifier relationship

The matching vendor source is `drivers/gpu/drm/panel/panel-simple.c` in the
local vendor checkout identified above:

- `panel_simple_disable()` and `panel_simple_unprepare()` set
  `p->vcc5v_en_gpio` to 0; `panel_simple_prepare()` sets it to 1.
- The board DTS labels GPIO3_C3 as `vcc5v_en_gpio`; this is Linux GPIO 115 and
  the live GPIO diagnostic shows it owned by `vcc5v_en_gpio`.
- The same callbacks toggle GPIO3_C5 (Linux GPIO 117), labeled
  `amp_en_gpio`, off during display teardown and on during prepare. The
  amplifier enable is therefore coupled to display power transitions.
- The DTS contains a `wifi_vcc_en_gpio` property for GPIO2_B1, but the
  corresponding field and request/control code in `panel-simple.c` are
  commented out. This property is not a functioning independent Wi-Fi power
  control in the current driver.
- The DTS `vcc_host` fixed 5 V regulator block is commented out; the enabled
  `usb20_otg` node has no declared `vbus-supply` in this board DTS. The power
  relationship is therefore not modeled as independent regulator consumers.

The live `/sys/kernel/debug/gpio` read showed GPIO 115 owned by the panel
driver and GPIO 117 owned by `amp_en_gpio`, both high while Home was active.
No GPIO was written or otherwise manipulated during this investigation.

## Wi-Fi reconnection and parent preference

Blue currently has `/storage/.config/kiddos/wifi-enabled.conf` set to
`wifi-enabled=1`. ConnMan reports `State = online`; Wi-Fi is powered and
connected. The owner reports ConnMan service `AutoConnect=true`. During the
observed adapter re-enumerations, the wireless health log records periods of
`wifi=unavailable` followed by `wifi=online` without a reboot or USB reset
from the health-check service.

The boot Wi-Fi policy applies the persisted `wifi-enabled=0|1` choice through
ConnMan. The recovery health check explicitly accepts the parent's disabled
state, and after a boot is healthy it only logs current connectivity; it does
not reset USB or force the radio on. ConnMan's existing AutoConnect behavior
is currently restoring service, so an additional reconnect daemon or policy
change is not justified by the observed evidence. The existing policy and
startup regression tests pass.

## Permanent fix and validation gate

The safest permanent correction is to separate panel, USB-host/Wi-Fi, and
amplifier power ownership. First confirm the exact Blue board revision and
rail wiring from the schematic or a controlled bench measurement. Then make
USB VBUS independently supplied and represented by a regulator referenced by
the USB host (`vbus-supply`); keep that supply enabled while the parent's
persisted Wi-Fi preference is on. Give the LCD and amplifier independent
consumers so DRM panel disable/unprepare cannot switch them inadvertently.
The panel driver should control only panel-specific rails. Use GPIO/regulator
polarity through the proper descriptor/regulator APIs rather than silently
reusing a panel GPIO as a shared board power switch.

If the board cannot be electrically separated before Christmas, a candidate
kernel workaround would keep GPIO 115 asserted across display disable and
unprepare, while retaining panel-specific reset and bias sequencing. Do not
apply that workaround until the schematic confirms that leaving this 5 V rail
on is electrically safe. Risks include higher idle battery draw, heat,
panel power-sequence or reset faults, audio amplifier behavior, and changing
the adapter's power-up timing. Any candidate requires an offline build, boot
and rollback image, then physical tests of repeated Home↔game↔video
transitions, Wi-Fi enabled and disabled by Parent Center, panel off/on,
brightness, audio, cold boot, and battery/thermal behavior. Monitor GPIO,
USB enumeration, ConnMan association, and saved configuration throughout.

No kernel, DTB, wireless driver, GPIO, or Wi-Fi configuration was changed.
No image was rebuilt or flashed and no reboot was performed. No Wi-Fi-specific
runtime component was deployed. A separate KiddOS gameplay correction was
deployed later through the authorized runtime updater; it does not change
panel, Wi-Fi or recovery behavior. Blue remains online with KiddOS Home and
ConnMan connected. Host free space remains above the 15 GiB minimum.

## Automated checks

- `tools/release-image/tests/wifi-policy-test.sh` — PASS.
- `tools/release-image/tests/wifi-startup-recovery-test.sh` — PASS.
- `tools/release-image/tests/offline-network-recovery-test.py` — PASS.
- Read-only Blue checks — PASS: `/flash/KERNEL` and DTB match the accepted
  hashes; runtime-integrity, Home, hardware, ConnMan, and SSH are active;
  `/storage` and `/storage/roms` are mounted; Wi-Fi is connected.
- No automated test was used as physical acceptance. This investigation did
  not deliberately provoke a display power cycle or USB disconnect.

## Christmas release disposition

Closed for Christmas delivery without changing the kernel, DTB, GPIO policy,
wireless driver, or ConnMan recovery policy. The confirmed userspace display
handoff is required by the current separate fullscreen clients; keeping KiddOS
SDL ownership across RetroArch/MPV startup is not a safe narrow correction.
ConnMan already reconnects after the adapter re-enumerates and respects the
parent's saved Wi-Fi preference, so a new retry daemon would add competing
radio policy without addressing the power interruption. Continue to use the
existing startup policy and AutoConnect behavior for this release.

The shared-rail diagnosis, evidence limits, and proposed regulator/panel-power
separation above are retained for post-Christmas board and kernel work. Confirm
the schematic or measure the rail before preparing a candidate kernel change;
no device-side workaround was made during this closure.
