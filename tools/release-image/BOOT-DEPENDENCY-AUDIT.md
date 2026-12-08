# Boot dependency audit

| Area | Retained dependency and responsibility | Ownership decision |
|---|---|---|
| Boot ROM / U-Boot | Existing board boot chain loads `KERNEL`, initramfs, and DTB from RETROPIXEL. The FAT logo is a data file consumed by the existing bootloader. | Retain unchanged. No bootloader rebuild. |
| Kernel / device tree | Accepted Linux 4.4.189 kernel and the exact accepted PWM/backlight Linux DTB provide SoC, panel, power, input, wireless, and audio device support. | Retain hardware support. Repack only appended initramfs for early diagnostics and 720p splash; kernel executable prefix is verified unchanged. |
| Initramfs | Mounts RETROPIXEL, STORAGE by the fixed UUID, and GAMES at `/storage/roms`, then switches root. Supplies early boot logging and existing error recovery. | Retain mount behavior. Add only a bounded STORAGE-failure FAT diagnostic fallback and `/splash/splash-720.png`. |
| SYSTEM / platform libraries | Vendor SquashFS has the systemd build, libc, graphics stack, ALSA, SDL, DRM/framebuffer support, input/audio/power libraries, command-line utilities, and emulator/media playback dependencies. | Retain as compatible platform dependency; patch target, configuration, and service enablement offline. |
| Systemd core | `sysinit.target`, `basic.target`, `multi-user.target`, journald, local-fs, udev, machine-id, overlay merge, time sync, and shutdown targets. | Retain conventional system initialization. `default.target` now points to `kiddos.target`. |
| Storage / GAMES mount | Initramfs mounts the complete EXT4 STORAGE filesystem and exFAT GAMES volume. Product contract mounts GAMES at `/storage/roms`. | Retain compatible mount mechanism; all directories and defaults are prebuilt. Explicitly retain execution on GAMES for the KiddOS binaries. No normal first-boot resize. |
| Display / GPU | Kernel panel/backlight DTB, vendor DRM/framebuffer drivers, vendor graphics libraries, and the accepted frontend. | Retain proven hardware stack; do not replace kernel/DTB. KiddOS owns Home startup. |
| Input / audio / power | Kernel input and audio drivers, ALSA configuration, battery monitor, and accepted KiddOS hardware server. | Retain drivers and battery reporting; KiddOS hardware service owns controls/audio policy. Disable duplicate stock key, LED, headphone, and volume scripts. |
| Wireless | Kernel wireless support, accepted Aircrack module overlay, native overlay service, ConnMan, D-Bus, and the existing one-boot unclean-failure fallback. | Retain the recovery mechanism; preprovision accepted driver selection and keep Wi-Fi disabled by default. No extra startup reboot. |
| Emulator / media playback | Existing RetroArch, Gambatte core, mpv, SDL, audio/video libraries and accepted ROM-launcher behavior. | Retain platform components and required core/support files. KiddOS Home replaces EmulationStation as frontend. |
| KiddOS services | Runtime integrity, identity, hardware server, Wi-Fi preference, diagnostics, storage sync, and KiddOS Home units. | KiddOS-owned explicit services; diagnostics are best effort and not a dependency of Home. |
| Removed stock startup | `fs-resize.service/target`, resize marker, `userconfig.service`, `usercache.service`, bulk-copy scripts, `amberelec.target`, `amberelec-autostart.service`, EmulationStation, stock RetroArch frontend service, WebUI, stock SMB/Avahi discovery, stock duplicate volume/key/headphone/LED helpers, debug-shell config, and last-game startup. | Mask, remove from generated SYSTEM, or omit their enablement. Required platform behavior is retained explicitly. |

## Remaining vendor dependencies

The image continues to use the vendor bootloader, kernel, device tree, initramfs mount logic, SquashFS package layout, system libraries, kernel overlays, ConnMan, battery monitor, emulator/media binaries, and the accepted hardware-specific libraries. This is intentional: the architecture removes stock installation and frontend ownership without turning this assignment into a kernel or distribution rewrite.

## Ordering checks

`kiddos.target` follows `multi-user.target`. KiddOS Home requires successful runtime integrity and hardware-service startup and waits for the prebuilt storage mounts and retained emulator overlay mounts. The wireless selector is required before kernel-overlay merge; its consumer runs before module loading. Early diagnostics and journal placement are independently wanted by `sysinit.target`. Diagnostic services do not `Require=` STORAGE or KiddOS Home. The final image build runs `systemd-analyze verify` against the assembled SYSTEM tree.
