# Media Manager UX exFAT acceptance — December 8, 2026

## Scope and isolation

Acceptance ran on branch `ux/dynamic-managed-devices-2026-12-08` against a
512 MiB regular file at `build/ux-acceptance/exfat-loop-test.img`, formatted as
exFAT with label `KTEST` using exfatprogs 1.4.3. UDisks mapped it as
`/dev/loop0` and mounted it at `/run/media/hawk/KTEST`. Before tests,
`findmnt` reported `/dev/loop0 exfat`, and `losetup` resolved the loop backing
file to that exact workspace image. The Python test process ran as user `hawk`
(UID 1000), not root.

Each service and GUI test wrote under a uniquely named directory inside the
verified image. Libraries, source media, artwork, prepared media, and migration
fixtures were temporary and isolated from the owner's library. No physical
card, handheld, firmware, or factory image was accessed. After the final suite,
the image was unmounted, `fsck.exfat -n` reported it clean, the loop device was
detached, and the disposable image was removed. The ignored GUI screenshots
from the earlier visual pass remain under `build/ux-acceptance/screenshots/`.

## Results

The service integration test passed on exFAT. It registered a dynamic profile,
published the identity marker, performed initial and incremental replacement
syncs, injected interruption at both `old_moved` and `published` transaction
boundaries, and resumed successfully. An unowned destination collision was
rejected without changing the file, and no-overwrite metadata publication
preserved both the competing destination and pending file. Synthetic save,
preference, runtime, and unrelated-file sentinels were unchanged after initial
sync, incremental update, and recovery.

All three Qt exFAT acceptance tests passed:

- `test_gui_registration_media_collection_sync_and_reconnection` retained a
  manual selection through timer polling, cleared it when the stable token or
  identity changed, recovered a failed registration publication, recognized
  the registered card, synchronized a playlist, and verified removal and
  reconnection recognition.
- `test_dynamic_device_four_category_sync_incremental_and_preservation_on_exfat`
  created and registered a new user-named profile from the detected-card
  workflow, synchronized Games, Movies, Music, and TV Shows through the Qt
  preview and confirmation flow, then removed a game assignment incrementally.
  The source game remained in the shared library. Synthetic save, preference,
  runtime, and unrelated-file sentinels remained byte-identical on the exFAT
  volume.
- `test_migrated_blue_reservation_recovers_on_exfat` migrated an isolated v1
  library containing Blue's reserved UUID, verified the automatic pre-v2
  backup, and finished registration against an empty control directory on the
  exFAT volume. The UUID in the resulting marker matched the existing
  reservation, and the UI changed to `Recognized Blue`.

The complete desktop suite ran **55 tests: 53 passed, 2 skipped**. The two
skips were the Windows-only junction test and the opt-in transfer above 4 GiB.
Both exFAT test suites ran rather than skipping. No application defect was
demonstrated. A test-harness variable/reference issue found while strengthening
the service case was corrected before the passing run.

Run the current desktop and exFAT acceptance suite from the repository root
with a disposable loop image mounted at the supplied exFAT root:

```sh
KIDDOS_EXFAT_TEST_ROOT=/run/media/hawk/KTEST \
KIDDOS_EXFAT_TEST_IMAGE=/absolute/path/to/build/ux-acceptance/exfat-loop-test.img \
KIDDOS_TEST_FFMPEG=/usr/bin/ffmpeg \
QT_QPA_PLATFORM=offscreen PYTHONPATH=desktop \
build/phase5-arch/venv/bin/python -m unittest discover -s desktop/tests -v
```

The tests independently verify the mount filesystem, loop-device source, and
backing-image path before writing. Use only an image created for this test and
run Python as the normal desktop user.

## Owner physical acceptance remains separate

The exFAT integration result is automated evidence, not physical acceptance.
When ready, launch the application as the normal user with the owner's existing
library path:

```sh
PYTHONPATH=desktop build/phase5-arch/venv/bin/python desktop/main.py \
  --library "$HOME/KiddOS-Media-Library"
```

The first launch makes a verified adjacent
`library.sqlite3.pre-v2-*.bak` before migrating a v1 library. For the existing
Blue reservation, insert Blue's card, open **My Devices → Blue → Sync**, and
choose **Finish registration** if the UI reports that registration needs
finishing. Confirm that the card changes to **Recognized Blue** before using
the ordinary sync workflow. Do not format the card, create an identity marker
manually, or replace the reservation. Stop if the application reports a
mismatched, duplicated, or ambiguous identity. Review the sync preview before
confirming, then wait for the OS safe-removal confirmation before unplugging.

The owner still needs to assess actual registration, playback, physical
removal/reconnection, and usability. Windows acceptance and the graphical
provisioning wizard are outside this exFAT follow-up.
