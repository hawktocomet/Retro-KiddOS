# KiddOS Owned-Boot Image Builder & SD Card Flasher

Builds a fixed-geometry **8 GB (7,948,206,080-byte) DOS/MBR image** with all three partitions (`RETROPIXEL`, `STORAGE`, and `GAMES`) pre-created for immediate first boot—no on-device resize or reboot required.

## Host Prerequisites (Arch Linux)

    sudo pacman -S --needed base-devel git python cmake ninja pkgconf aarch64-linux-gnu-gcc dtc squashfs-tools mtools dosfstools e2fsprogs exfatprogs parted fakeroot imagemagick udisks2
    sudo systemctl enable --now udisks2.service

## Required Firmware Inputs (`~/kiddos-factory-inputs/`)

- `RETRO-PIXEL-POCKET-V1.1.3.img`
- `candidate-pwm-owned-backlight-linux.dtb`
- `8188eu.ko`

## One-Command Build

    git pull origin main
    ./tools/release-image/build.sh

## One-Command Flash & Host-Side `GAMES` Expansion

    ./tools/release-image/flash-sd.sh /path/to/output/kiddos-green-development-expandable.img /dev/mmcblk0

`flash-sd.sh` verifies the SHA-256 readback and automatically expands `GAMES` (`p3`) to fill larger SD cards (32 GB+) on the host before ejecting.
