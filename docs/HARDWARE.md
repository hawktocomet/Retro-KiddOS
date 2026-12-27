# Hardware Target

## Device

FunnyPlaying Retro Pixel Pocket.

Specifications:
- Architecture: AArch64 (Rockchip RK3326, quad-core)
- Kernel: Linux 4.4.189
- Memory: ~926 MiB LPDDR3
- Display: 720 x 720 square IPS panel
- Storage: 3-partition SD card (`BOOT` FAT32, `STORAGE` ext4, `GAMES` exFAT)

## System architecture

KiddOS boots directly into `kiddos.target` without EmulationStation:
- `retropixel-server` (`device/hardware-service/`) manages audio routing, parent volume limits, backlight brightness, and battery status.
- `kiddos-ui` (`device/working-ui/`) renders the 720 x 720 SDL2 frontend, launches games via RetroArch (`gambatte_libretro.so`), and plays movies/TV shows via `mpv` with live battery and aspect-ratio overlays.
- Wi-Fi (`8188eu`) stays off by default on boot until enabled in the PIN-protected Parent Center.
