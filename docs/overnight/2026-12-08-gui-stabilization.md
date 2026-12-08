# KiddOS Media Manager GUI Acceptance and Stabilization — December 8, 2026

## Diagnosis

The SD Card Sync page rebuilds its volume dropdown during the 3.5-second
discovery refresh. It saved the selected token, but restored it only when the
current device had no local card record. A failed Blue registration leaves the
reserved UUID in the library with an empty on-card control directory and no
identity marker. The UI treated that pending record as an unavailable
registered card, reset the dropdown to its placeholder on every refresh, and
blocked the selection needed to retry registration.

## GUI correction

- A manually selected unregistered volume now survives refresh only when its
  stable token, binding, and marker are unchanged. Removal, identity changes,
  inventory errors, duplicate matches, or switching the selected handheld
  clear the manual selection.
- When a device has a reserved volume, an empty accepted manifest, no pending
  synchronization, and exactly one matching volume with no identity marker,
  the UI reports pending registration and selects that reserved GAMES volume
  so the existing safe `SyncEngine.register()` retry path can finish.
- A successfully registered card is selected only when its marker uniquely
  matches the local identity and reserved volume. Removal clears the current
  selection; reconnection of the same registered identity is recognized again.
- Adjacent refresh audit: Media Library already retained its selected item.
  Device Collections lost a selected row on refresh, and Activity lost its
  selected log entry and scroll anchor. Both now restore those positions when
  the underlying row still exists. Changing collection devices clears the
  prior device's selection.

The card identity checks, registration reservation rules, destination
revalidation, ownership manifest, and sync recovery safeguards remain in
`SyncEngine`; this GUI change does not weaken them.

## Automated Qt acceptance

Added `desktop/tests/test_gui_acceptance.py`. The test drives actual Qt combo
boxes, buttons, confirmation dialogs, and the ordered-members dialog. It uses
an isolated temporary library and a test directory on a verified exFAT mount
backed by the exact supplied loop image. The interaction covers:

1. Selecting Blue and an unregistered GAMES volume.
2. Preserving selection through repeated polling refreshes.
3. Clearing selection when the volume token changes or Blue/Purple selection
   changes.
4. Injecting a failed first registration after the local reservation is
   written, then retrying that registration through the GUI.
5. Recognizing the registered card.
6. Importing and preparing a synthetic WAV track with FFmpeg, creating a
   playlist, assigning it to Blue, and retaining collection/activity selection
   through refresh.
7. Previewing and synchronizing that playlist to the disposable exFAT volume.
8. Clearing selection on removal, recognizing the same card after reconnection,
   clearing it when the card marker changes, and recognizing it after the
   expected marker is restored.

The GUI acceptance test passed on December 8, 2026 with a 256 MiB exFAT
filesystem backed by
`build/gui-acceptance-exfat/test-games.exfat`. The test verified that the
mounted loop device mapped to that exact regular file and created/removes its
own uniquely named test directory. No physical device, owner's library, or
owner media was accessed. The existing service-level exFAT integration test
remains separate.

Run the full desktop suite, including this Qt and exFAT workflow, with:

```sh
QT_QPA_PLATFORM=offscreen PYTHONPATH=desktop \
  KIDDOS_EXFAT_TEST_ROOT=/path/to/disposable/exfat/mount \
  KIDDOS_EXFAT_TEST_IMAGE=/absolute/path/to/the/matching-loop-image \
  KIDDOS_TEST_FFMPEG=/usr/bin/ffmpeg \
  build/phase5-arch/venv/bin/python -m unittest discover -s desktop/tests -v
```

The test refuses to run as root and checks that the supplied mount is exFAT on
a loop device backed by the supplied image. It does not create or attach the
loop device itself.

## Physical retry

Automated GUI acceptance is not physical acceptance. To retry on the owner's
card, use the same local library path as before so the Blue reservation is
available, launch as the normal desktop user, select Blue and the intended
GAMES volume, then choose **Register selected card**. The dropdown should now
remain selected through refresh; the status identifies pending registration.
After the retry, expect **Recognized Blue**. Preserve the card and exact error
if registration still fails. Use **Safely remove card** before unplugging.

Physical import, sync, visual usability, removal, and reconnection acceptance
remain pending owner evaluation. Firmware, compact images, and devices were not
changed.
