# Development and hardware verification guide

Host compilation, regression testing, and SD card image builds for Retro-KiddOS.

## Host build dependencies (Arch Linux)

sudo pacman -S --needed base-devel cmake python python-pillow sdl2 sdl2_image sdl2_ttf mpv ffmpeg imagemagick squashfs-tools dosfstools mtools exfatprogs parted aarch64-linux-gnu-gcc

## Host regression tests

for test in device/working-ui/tests/run-*-tests.sh; do bash "$test"; done
bash device/shared/tests/run-shared-control-tests.sh
make -C device/hardware-service test
python3 tools/release-image/tests/factory_audit_test.py

## Image build and SD card flash

./tools/release-image/build.sh
./tools/release-image/flash-sd.sh /path/to/output/kiddos-green-development-expandable.img /dev/mmcblk0
