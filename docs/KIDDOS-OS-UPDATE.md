# KiddOS OS updates from Linux

The guarded Linux updater can be run directly from this repository:

```sh
sudo ./tools/kiddos-update /dev/mmcblk0 /path/to/kiddos-os-update.zip
```

It accepts one explicit removable physical disk and requires the existing
`RETROPIXEL`, `STORAGE`, and `GAMES` partition layout. Loop devices, fixed
disks, malformed layouts, and ambiguous device paths are rejected. The ZIP
manifest is checked before the updater touches card mounts.

The command delegates all card operations to `tools/kiddos_install.py` and
`tools/kiddos_os_bundle.py`. It revalidates device identity and partition
geometry, verifies UI/SYSTEM/inventory coherence, keeps the default STORAGE
backup under `~/KiddOS-Backups`, retains host rollback copies, verifies files
after installation, unmounts and flushes the card, and reports safe removal.
`--backup-dir /path` selects another host backup directory. `--no-backup`
explicitly skips the STORAGE image backup; verified rollback copies remain
enabled.

This command has automated mock-device tests only. It has not been used to
update Green; the physical command-line update success reported for the stable
Pass 8 checkpoint came from the existing update workflow.

## Pass 10 and rollback

Pass 10 uses `kiddos-os-update-v3`: the package carries SYSTEM and accepted
boot files only. Its inventory validates the immutable runtime components in
SYSTEM, and its explicit legacy allowlist lets the updater remove only known,
unchanged factory runtime copies from GAMES. Unknown or modified files are
kept. Pass 8 `kiddos-os-update-v2` packages remain supported for rollback.

Install the candidate on Green after reviewing the physical validation gate:

```sh
sudo ./tools/kiddos-update /dev/mmcblk0 /home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-boot-optimization-pass10-green/kiddos-os-update.zip
```

Return to the validated Pass 8 architecture with:

```sh
sudo ./tools/kiddos-update /dev/mmcblk0 /home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-boot-optimization-pass8-wifi-on-demand-fix-green/kiddos-os-update.zip
```
