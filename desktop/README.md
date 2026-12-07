# KiddOS Media Manager

Windows x64 personal release candidate. The executable lives in a one-directory package. Keep its adjacent _internal folder with it. On first run select a local fixed NTFS directory for the library, database, artwork and permanent preparation cache. Keep enough free space for preparation and retained media.

1. In **Media Library** select a category and import files or a folder. Sources stay in their original locations. Titles, adjacent pictures and supported embedded track art are reused. Edit titles and replace missing or ambiguous artwork in preview. The candidate encoding profile is automatic and needs physical playback qualification.
2. For **Music · Playlists** create a named playlist, import a folder directly, or use **Edit order** to add existing tracks. For **TV Shows · Seasons** import a season folder or build it from imported episodes. Correct episode titles/order and set show artwork. Changing track order changes ordinal paths and can make a previous handheld listening checkpoint unavailable. The manager does not edit handheld preferences.
3. Add games, movies, playlists or seasons to one or more device collections. Use **Device Collections** to review and remove assignments. Collection edits leave central media and cache intact. Review uncertain ROMs; arcade remains blocked pending evidence for the installed FBNeo revision and DAT.
4. Use **SD Card Sync** only with an authorized physical test card until acceptance. Select the device and GAMES volume and explicitly register once. Review additions, replacements, removals, unchanged paths and space before applying. Source changes require re-preparation. Manual and unrelated files remain outside manager ownership. If a transfer is interrupted, reconnect the same card and review the pending transfer. Discard is available for unpublished staging. If published recovery reports a conflict, retain the card and library journal for investigation.
5. After verified completion, use Windows **Safely Remove Hardware**. If Windows reports the card is in use, close open files and retry. Never remove the card while transfer or verification is active.

The Windows candidate binds registration to a Windows volume GUID and a dedicated on-card logical ID. A reformatted or differently enumerated card can require support. Two observed matching markers block synchronization. A lone exact clone can be indistinguishable if Windows reports identical evidence. This release offers no boot, Linux STORAGE, recovery, save backup, networking, or device-settings controls.

Artwork lookup is offline by default. To opt into TMDB movie and show posters,
launch with a personal API read token available as the process environment
variable KIDDOS_TMDB_TOKEN. This sends only the requested title and year.
Multiple matches, unavailable service, missing years and missing posters fall
back to manual artwork. No token is retained in the library.
Set KIDDOS_PUBLIC_ART=1 to opt into Libretro box art for identifiable
cartridge filenames and Cover Art Archive lookup for tracks with a tagged
MusicBrainz release ID. These lookups send only the public artwork key.

## Build and test

Use the pinned [Phase 5A environment](../tools/phase5a/README.md). From the root:

```powershell
$env:PYTHONPATH = 'desktop'
$env:KIDDOS_TEST_FFMPEG = (Get-ChildItem build/phase5a/ffmpeg -Filter ffmpeg.exe -Recurse | Select-Object -First 1).FullName
& build/phase5a/locked/Scripts/python.exe -m unittest discover -s desktop/tests -v
# Set KIDDOS_TEST_LARGE=1 to include the optional >4 GiB disposable transfer test.
& desktop/package.ps1 -Python build/phase5a/locked/Scripts/python.exe -FFmpegBin (Split-Path $env:KIDDOS_TEST_FFMPEG)
```

The package script verifies the Windows Gyan 9.1 Essentials binaries. PyInstaller and dependency pins are in tools/phase5a/requirements-package.txt. The bundled FFmpeg/FFprobe are separate GPLv3 Windows binaries with their original notice. The package is a local Windows build for personal use. Public redistribution has separate clearance and corresponding-source work.
