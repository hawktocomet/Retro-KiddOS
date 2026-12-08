# Linux exFAT Publication and Blue Registration Recovery — December 8, 2026

## Physical GUI acceptance report

The owner reports:

- Native Arch application launch: passed.
- Physical SD discovery: passed.
- GAMES selection: passed.
- Blue card registration: failed while publishing `.identity.json` with
  `Operation not permitted`.

The failure was caused by `rename_new()` creating a hard link and unlinking the
source. Linux exFAT does not support hard links. Registration had already
reserved Blue's UUID in the local database and created an empty
`.kiddos-media-manager` directory on the card. The registration retry path
already accepts that state and reuses the reserved UUID; it does not need to
clear or recreate the local record.

## Fix and filesystem audit

On Linux, `rename_new()` now calls `renameat2()` with `RENAME_NOREPLACE`. The
Linux exFAT implementation accepts this flag ([kernel implementation](https://linux.googlesource.com/linux/kernel/git/torvalds/linux/%2B/7711f4417f1870e4bfbee1a7d501f789255bc7aa/fs/exfat/namei.c)). The move remains atomic and
fails if the destination exists, preserving the collision checks used by
registration, staged publication, rollback-file creation, and recovery.
Windows retains its previous `Path.rename()` behavior. Other non-Linux POSIX
hosts retain their prior fallback.

The Linux Media Manager code does not create symlinks, set POSIX permissions or
ownership, or depend on extended attributes. It uses ordinary file/directory
creation and removal, `fsync()` on files, no-overwrite renames for new
publication, and intentional replacement rename for the card manifest.
Windows reparse-point attributes and handle pinning remain isolated in the
Windows adapter.

## Regression and exFAT integration results

- SyncEngine tests cover registration retry with a reserved Blue identity and
  empty control directory, no-overwrite collisions, incremental replacement,
  rollback-file recovery, and interrupted publication recovery.
- An actual 128 MiB exFAT filesystem, formatted on an assignment-owned regular
  file and mounted through a loop device, passed the opt-in integration test.
  The test verified that the mounted loop device mapped to that exact file.
  Registration, synchronization, incremental replacement, destination
  collision preservation, recovery after `old_moved`, recovery after
  `published`, and no-overwrite rename all passed.
- The integration test ran as the normal desktop user. UDisks unmounted the
  filesystem and deleted the loop mapping afterward; the temporary image was
  removed. No physical block device was targeted.
- Desktop regression suite: 33 tests run, 7 expected skips; focused SyncEngine
  suite: 15 tests run, 2 expected skips. The opt-in exFAT loopback integration
  test passed separately.

The physical card and the owner's Media Manager library were not accessed by
this correction. The owner's earlier physical GUI results remain the only
physical evidence. Full content synchronization and media acceptance remain
pending.

## Retry Blue card registration

Use the same local library path as before so the existing Blue UUID reservation
is available. Run the application as the regular desktop user, never with
`sudo`:

```sh
PYTHONPATH=desktop build/phase5-arch/venv/bin/python desktop/main.py \
  --library "$HOME/KiddOS-Media-Library"
```

Then:

1. In **SD Card Sync**, select **Blue** and refresh the card list.
2. The GUI stabilization fix now reports **Registration pending for Blue** and
   selects the unique GAMES volume matching the existing reservation when its
   identity marker is absent. Verify that it is the previously used card.
   See the [GUI stabilization report](2026-12-08-gui-stabilization.md) for the
   diagnosed dropdown reset and automated Qt recovery evidence.
3. Choose **Register selected card** and confirm that this is Blue's card.
4. Confirm the status changes to **Recognized Blue**. The retry reuses the
   reserved UUID and publishes `identity.json`; the empty control directory is
   expected.
5. Do not delete database rows or card files, reformat the card, or register it
   to another device. Stop if the volume is not recognized as pending or
   registration still fails, and preserve the exact error for diagnosis.

After registration is recognized, use **Safely remove card** before unplugging.
The separate full functional and four-category media acceptance is still
required.
