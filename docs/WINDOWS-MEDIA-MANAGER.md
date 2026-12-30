# Windows Media Manager

This is the native Windows candidate, not a separate application. Test on a
spare KiddOS card before using it on a child's handheld.

## Media

Install Python with Tkinter, Pillow and FFmpeg, then run:

    python tools/kiddos_media_packager.py

The Windows library defaults to `D:\KiddOS Media` if that directory exists.
Install the appropriate GPU driver; the application probes supported FFmpeg
encoders, including AMD AMF. Windows local source videos are read directly.

Insert a preformatted KiddOS SD card. Windows must expose the exFAT **GAMES**
partition with a drive letter; the FAT32 **RETROPIXEL** partition must also be
recognizable. If Windows offers to format the unreadable Linux STORAGE
partition, **cancel**. The scan only accepts non-system USB/SD/MMC MBR disks
with exactly three partitions in order: FAT32 RETROPIXEL, Linux-type STORAGE,
and exFAT GAMES. STORAGE is checked by its partition type and nonzero size
because Windows cannot read its EXT4 label. The GAMES volume must have a
KiddOS runtime marker. Cards are hidden if more than one detected disk has a
GAMES label, since that makes volume-label mounting ambiguous. Linux discovery
also excludes loop devices and non-removable virtual disks, including mounted
build image templates.
Select the card, scan its contents, select media to add or remove, then Apply
Changes. Finish & Eject requests native Windows hardware ejection. If Windows
refuses, close any open card files and use the taskbar's Safely Remove Hardware;
do not unplug until Windows confirms.

## OS updates

The native Windows updater accepts a **portable update ZIP**, not a raw
disk image. Generate the bundle once on the Linux build host from a validated
three-partition image (read-only loop mounts):

    bash tools/release-image/export-update-bundle.sh /path/to/kiddos-os.img /path/to/kiddos-os-update.zip

Alternatively publish both the validated image and matching ZIP to your shared KiddOS Media directory in one command:

    bash tools/release-image/publish-os-library.sh /path/to/kiddos-os.img '/path/to/KiddOS Media'

The publisher verifies both shared copies before replacing the fixed filenames `kiddos-os.img` and `kiddos-os-update.zip`. Each file is replaced separately; do not start an OS update while publishing. Media Manager automatically selects the appropriate file from its library directory by operation: ZIP for an update, IMG for a fresh installation.

Copy the ZIP to the Windows PC or shared library. Launch Media Manager from an
Administrator PowerShell to allow the default read-only STORAGE backup, insert
a **spare** KiddOS card, and select the update ZIP on the OS Update tab. Both
the FAT32 RETROPIXEL and exFAT GAMES volumes need drive letters. Do not format
or modify STORAGE. If necessary, assign a drive letter to RETROPIXEL through
Disk Management, without formatting it.

The updater validates the bundle inventory and checksums, stages replacement
files, backs up the complete EXT4 STORAGE partition to
`~/KiddOS-Backups/*.ext4.img`, checks the backup hash, then replaces boot files
and the .kiddos runtime. It reads raw STORAGE sectors only, **never writes raw
sectors**, and preserves game/media folders and the STORAGE partition. On a
normal commit failure it attempts rollback; power loss or card removal during
the update is not atomic. Retain a known-good recovery SD card and do not boot
a card if rollback fails. A raw STORAGE backup can be restored using Linux
after confirming the exact target partition.

Both platforms now use ZIP for an in-place update and IMG for a fresh installation. The prior Linux CLI raw-image workflow remains available. See [OS provisioning](OS-PROVISIONING.md) for the fresh-install candidate, including the Windows offline-device restriction.

## Tests

    python -m unittest discover -s tools/tests -p "test_*.py" -v

The tests exercise discovery fixtures, revalidation, media paths, backup and
checksum handling, update rollback and the media conversion pipeline. Physical
Windows card discovery, safe ejection, administrator raw reads, and handheld
boot after Windows update still require qualification.
