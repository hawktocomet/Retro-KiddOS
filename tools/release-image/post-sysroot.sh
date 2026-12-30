#!/bin/sh
# Sourced by the retained initramfs after SYSTEM is mounted at /sysroot.
# This replaces its embedded vendor splash with the native-size KiddOS logo.
KIDDOS_SPLASH=/sysroot/usr/share/kiddos-release/branding/kiddos-boot-logo-720.png
if [ -f "$KIDDOS_SPLASH" ]; then
    SPLASHIMAGE="$KIDDOS_SPLASH"
fi
