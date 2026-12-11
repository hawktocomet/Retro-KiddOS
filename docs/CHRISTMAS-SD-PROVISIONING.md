# Christmas SD-card preparation procedure

**Status:** procedure prepared December 11, 2026; no card was written. The
owner must choose each device's final games and media. Keep one independent
content/configuration set and backup for Blue and Purple.

## Important artifact boundary

The preserved December 9 raw image is
`build/factory-release/20261209-final-stabilization-aa217b0/kiddos-owned-boot-2026-12-07.img`,
SHA-256 `c29d182b045911c415d630915fac69e2317298b376eb00eecbb9e299027a668d`.
It is content-free, but it predates the accepted December 10–11 frontend and
assets. It is **not** a final Christmas card image. The December 11 work did
not build an image. Do not flash that older image as if it contained the
current accepted experience.

`tools/release-image/flash-test-card-linux.py` is restricted to the disposable
7,948,206,080-byte development card and its recorded partition layouts. Use
it only for its documented development-image purpose. It is not a general
Christmas-card writer. `tools/duplicate-sd-card.sh` can byte-clone one complete
card to another and verifies the clone, but also duplicates all preferences,
identity-related state, saves, resume checkpoints, and content. It must not be
used to create Purple from Blue without an explicit per-device reconciliation
plan. This document does not authorize either operation.

Before card preparation, freeze a matching current-UI runtime package and its
checksums for both devices, plus a verified OS payload appropriate to the
chosen existing cards. No current content-free image contains that complete
package, so a clean-image workflow is not ready to execute yet. Preserve the
current accepted Blue card and prior factory artifacts until a verified
package and the owner's selected content are ready.

## 1. Inventory and backup each existing card

For each handheld separately, record its stable `/dev/disk/by-id/` path, model,
serial, capacity, partition layout, active KiddOS generation, and free space.
Use `lsblk --bytes --paths -o NAME,TYPE,SIZE,TRAN,SERIAL,MODEL,RO,RM,LOG-SEC,FSTYPE,PARTTYPE,START,MOUNTPOINTS`
and `udevadm info --query=property --name <whole-disk>`; verify the chosen path
resolves to the expected whole device. Never infer the target from `/dev/sdX`
or `/dev/mmcblkN` numbering alone.

With all partitions unmounted and swap disabled, take a raw image and verify
it before changing that card:

```sh
export CARD_ID=/dev/disk/by-id/<verified-device-id>
export BACKUP="$HOME/KiddOS-card-backups/<device>-<date>.img"
sudo lsblk --bytes --paths -o NAME,TYPE,SIZE,MODEL,SERIAL,TRAN,MOUNTPOINTS "$CARD_ID"
sudo dd if="$CARD_ID" of="$BACKUP" bs=16M iflag=fullblock status=progress conv=fsync
sudo sync
sha256sum "$BACKUP" | tee "$BACKUP.sha256"
stat --printf='%s bytes\n' "$BACKUP"
```

Store the checksum separately from the card. For additional protection,
mount the backup read-only and inventory its files, then unmount it. Keep both
the raw backup and its checksum until that specific handheld passes acceptance.
Never overwrite the only known-good backup.

## 2. Prepare replacement or cloned media

Prefer a fresh replacement card for a destructive OS write. Verify the image
SHA-256 against its signed-off build manifest, confirm byte capacity and
logical sector size, confirm every partition is unmounted, and record the
destination's full identity immediately before writing. Use a reviewed writer
that supports the actual device/capacity, checks identity again under
privilege, refuses mounted partitions, flushes writes, and verifies a complete
readback. Stop if no writer supports that target; do not substitute the
test-card-only script or run raw `dd` by device name.

If reusing the existing card, first preserve its raw backup. Update its
existing system/runtime only with the owner-approved package and documented
integrity-preserving mechanism. Keep the prior executable/assets and update
manifest for rollback. Do not overwrite unrelated partitions or broad
configuration trees.

The raw cloned-card tool is suitable only when the owner explicitly wants an
identical whole-card clone and the destination is at least as large. It does
not isolate settings or saved progress. After a clone, per-device preferences,
PIN, Wi-Fi state, game progress, music state, and movie/TV resume checkpoints
must be deliberately reconciled from the destination's own backup; never
blindly retain Blue's values on Purple.

## 3. Install device-specific content

The owner supplies a separate chosen-content manifest for Blue and Purple.
Prepare each device's files in a staging directory away from the source
collection. Copy files; do not move, rename, or edit originals. Use the
existing [SD-card data contract](SD-CARD-DATA-CONTRACT-v1.md) and
[front-box-art standard](CONTENT-ARTWORK-STANDARD.md):

- Games in their supported platform folders, with same-stem front-box art;
  use arcade promotional flyers or official covers for Arcade.
- Movies in `movies/` with adjacent same-stem posters.
- Music under one directory per playlist, with `cover.png`/`cover.jpg`,
  tracks, and optional `<track filename>.cover.png/.jpg` sidecars.
- TV under `tvshows/<show>/`, with a show poster and `Season NN/` episode
  files named `SHOW - S##E## - EPISODE NAME.ext`.
- Keep all artwork at its source aspect ratio. KiddOS fits it into the
  existing tile and fills unused space with the active theme; do not bake
  platform or category badges into source images.

Copy only selected files and required runtime data. Keep the complete
`.kiddos/cheat-data/` tree, including `catalogs/<catalog-sha256>/`, checksums,
attribution and license, with the matching KiddOS executable. The executable
pins and validates the catalog offline. No ROM, media, or artwork belongs in
Git or a public release image.

Before copying, compare required bytes with the mounted GAMES free space and
leave margin for future saves and runtime updates. After copying, generate a
per-device SHA-256 inventory and compare source and destination counts, sizes,
and hashes. Run file-type checks, image decoding/dimension checks, duplicate
ROM/content checks, platform-folder checks, TV episode ordering checks, and
Parent Center catalog discovery checks. Do not count a matching title or image
as proof that an arcade ROM set is compatible.

Do not copy Blue's configuration or saves to Purple. Create or retain each
device's own `slots.conf`, `experience.conf`, PIN hash, theme, audio/brightness
limits, Wi-Fi preference, game display profiles, per-category display
profiles, game visual settings, and progress directories. Let Parent Center
create/change the PIN; never stage plaintext credentials. Preserve each
device's own `game-progress/`, `music-state/`, `movie-watch-later/`, and
`tv-watch-later/` folders from its verified backup. If the device is new,
initialize those settings independently through KiddOS.

## 4. Finalize and validate offline

After all copies and configuration steps, flush filesystems, unmount each
partition cleanly, confirm `findmnt` reports no mounted child partition, and
use the reader's safe-eject action. If the native reader cannot power off,
wait for completion, run `sync`, verify there are no open mounts, and remove
the card only after writes have stopped. Preserve the content inventory,
backup checksum, image/runtime checksums, and validation log alongside that
device's private preparation record.

Boot and qualify Blue and Purple independently. Check Home/category
assignments and Choose & Play discovery, artwork, controller behavior, parent
PIN, themes, audio/brightness, Wi-Fi preference, saves/resume, storage health,
shutdown, and cold boot. Restore the device's own backup if the new card fails;
do not reuse the other handheld's save/configuration backup.

The exact final content lists, final runtime package, supported production
writer for the chosen card models, and final Blue/Purple acceptance are still
owner-controlled. This workflow was documented only; no card, partition, or
device content was written during its preparation.
