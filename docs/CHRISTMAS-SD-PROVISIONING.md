# Christmas SD-card preparation procedure

**Status:** compact Christmas release package built and host-validated
December 12, 2026. No physical card has been written. The owner chooses each
device's final games and media. Keep one independent content/configuration
set and backup for Blue and Purple.

## Important artifact boundary

The December 9 image remains preserved at
`build/factory-release/20261209-final-stabilization-aa217b0/`; it is not the
Christmas release image. The current compact package is the host-validated
December 12 build described below. `tools/release-image/flash-test-card-linux.py`
remains restricted to the disposable 7,948,206,080-byte development card and
must not be used for Christmas provisioning. `tools/duplicate-sd-card.sh`
clones user state as well as software and is not the release preparation path.

### Current compact release package

Factory source commit: `168510d8f1cafb6377516e14bebba615afbc6a8a`.
Factory manifest validation commit: `4bcaa127dc57be37b080bd995d58667b61de0632`.
Compact builder commit: `9584fee6efddbdb4b812db841df5d7c5cf0a3eef`.

Factory outputs are in
`build/factory-release/20261211-christmas-release-6789fba/`:

| Artifact | Size | SHA-256 |
| --- | ---: | --- |
| `kiddos-christmas-release-2026-12-11.img` | 7,948,206,080 bytes | `e3268af46e859a65a13ab2ff5ee9c4f80be15aeca7a365ce6bf2866ef3ccaa36` |
| `kiddos-christmas-release-2026-12-11.img.gz` | 2,202,708,388 bytes | `c17ce7812dcbdf0e58faedda6516041c9605adad81e8a3f0dcdadfadb93b0e78` |
| `GAMES.template.exfat` | 4,710,203,392 bytes | `0acbbb7a93ec56d9528448bb2184e1a47e597d129b333a76d4c0e132b7e27fcb` |

Compact artifacts are in
`$HOME/Projects/Retro-Pixel-Pocket/KiddOS-MediaManager-Arch/build/compact-release/20261212-christmas-release-168510d/`:

| Artifact | Size | SHA-256 |
| --- | ---: | --- |
| `compact-os.img.gz` | 2,166,128,159 bytes | `ba83d21710d0842cfc548e59dd4dd8d4de4f56fcfc2b6cc76c344a8c1602e4c9` |
| `games-template.exfat.gz` | 36,030,954 bytes | `0bb411d4c356242762702233f61e202af1c68820a82dbd2aedc17aacd47749bc` |
| `manifest.json` | 29,505 bytes | `a6a0513baab7059cb23cb0a651672a2c99fc43b857b99fc39cdecddec174e2ab` |

Both directories contain `SHA256SUMS`; all listed files passed verification.
The OS payload is 3,238,002,688 bytes and the clean GAMES template is
4,710,203,392 bytes before growth to card capacity. GAMES contains the 124
required KiddOS runtime files/directories only. The factory Wi-Fi default is
off and includes no credentials, machine identity, personal media, games,
saves, or development seed. Connor's staged media and five checksum manifests
remain outside the image and were not changed.

The compact provisioner passed an end-to-end virtual 31,268,536,320-byte MMC
capacity run, including partition layout, exFAT expansion, filesystem checks,
runtime checksums and readback. This is host validation, not a physical write
or boot test. The card currently identified as
`/dev/disk/by-id/mmc-SDABC_0xaa00041b` (serial `0xaa00041b`, CID
`6f0303534441424310aa00041b01a701`) remains unchanged. Its old partitions
were mounted when audited. The current host session has no passwordless sudo
privilege, so the physical preflight/write stage remains unexecuted.

For this one card, the owner authorized erasing its existing contents. After
confirming the inserted card is still the same 31,268,536,320-byte native MMC
device and no other device is attached as `/dev/mmcblk0`, unmount its mounted
partitions and run the read-only preflight first:

```sh
export CARD_ID=/dev/disk/by-id/mmc-SDABC_0xaa00041b
export ARTIFACTS="$HOME/Projects/Retro-Pixel-Pocket/KiddOS-MediaManager-Arch/build/compact-release/20261212-christmas-release-168510d"
export RESIZER="$HOME/Projects/Retro-Pixel-Pocket/KiddOS-MediaManager-Arch/build/phase4-deps/exfat-resize-build/exfat-resize"
lsblk --bytes --paths -o NAME,TYPE,SIZE,TRAN,SERIAL,MODEL,RO,RM,LOG-SEC,FSTYPE,LABEL,UUID,MOUNTPOINTS "$CARD_ID"
udisksctl unmount -b /dev/mmcblk0p1
udisksctl unmount -b /dev/mmcblk0p3
if findmnt -rn -o SOURCE,TARGET | grep -q mmcblk0; then echo 'STOP: card still mounted'; exit 1; fi
sudo env KIDDOS_EXFAT_RESIZE="$RESIZER" python3 "$HOME/Projects/Retro-Pixel-Pocket/KiddOS-MediaManager-Arch/tools/release-image/provision-compact.py" \
  --artifacts "$ARTIFACTS" --target "$CARD_ID" --allow-existing-signatures \
  --confirmation 'KIDDOS PROVISION mmc-SDABC_0xaa00041b'
```

Inspect the preflight output. It must show the same stable identity, capacity,
sector size, partition plan, successful target revalidation and no mounts.
Only then run the same command with `--apply` appended. Do not substitute
`/dev/mmcblk0` for the stable path. The provisioner checks device identity
again, writes and reads back the entire compact OS, expands GAMES, validates
filesystems and runtime hashes, flushes native MMC writes, and reports that
the owner may safely remove the card. It deliberately does not require native
SD-reader power-off support. Preserve the output log and package checksums.
Do not put Connor's media on the card until the owner chooses and verifies
the final Blue collection.

## 1. Inventory and backup each existing card

For each handheld separately, record its stable `/dev/disk/by-id/` path, model,
serial, capacity, partition layout, active KiddOS generation, and free space.
Use `lsblk --bytes --paths -o NAME,TYPE,SIZE,TRAN,SERIAL,MODEL,RO,RM,LOG-SEC,FSTYPE,PARTTYPE,START,MOUNTPOINTS`
and `udevadm info --query=property --name <whole-disk>`; verify the chosen path
resolves to the expected whole device. Never infer the target from `/dev/sdX`
or `/dev/mmcblkN` numbering alone.

Before changing a card whose data must be preserved, unmount all partitions,
disable swap if applicable, and take a raw image and verify it:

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
Never overwrite the only known-good backup. The authorized disposable 32 GB
Christmas release card is the exception described above; its current contents
are not part of Blue's or Purple's recovery plan.

## 2. Prepare replacement or cloned media

Prefer a fresh replacement card for a destructive OS write. Verify the image
SHA-256 against its signed-off build manifest, confirm byte capacity and
logical sector size, confirm every partition is unmounted, and record the
destination's full identity immediately before writing. Use a reviewed writer
that supports the actual device/capacity, checks identity again under
privilege, refuses mounted partitions, flushes writes, and verifies a complete
readback. Stop if no writer supports that target; do not substitute the
test-card-only script or run raw `dd` by device name.

If reusing an existing card, preserve its raw backup unless the owner has
explicitly declared that card disposable and authorized full replacement.
For non-destructive system/runtime updates, use only the owner-approved
package and documented integrity-preserving mechanism. Keep the prior
executable/assets and update manifest for rollback. Do not overwrite unrelated
partitions or broad configuration trees.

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
