# KiddOS Media Manager Guide

`tools/kiddos_media_packager.py` is a cross-platform desktop utility for
preparing games, movies, TV shows, and music/story playlists once into a
reusable local or network library, sending selected items to any handheld SD
card, and updating the KiddOS operating system on existing SD cards without
losing saves, watch progress, or settings.

## Launching the Media Manager

    python3 tools/kiddos_media_packager.py

### Prerequisites

- **Python 3.10+** with Tkinter (`tk`)
- **`ffmpeg` and `ffprobe`** (required for converting Movies and TV Shows)
- **Pillow (`PIL`) or ImageMagick (`magick`)** (for resizing cover/poster artwork to `<= 720px`)

## Step 1: Prepare Media (Build Your Library)

1. Choose a category: **Game**, **Movie**, **TV Show**, **Music**, or **Story**.
2. Pick your source file(s) or folder and a cover/poster image.
   - **Movies & TV Shows** are automatically encoded to handheld-friendly H.264/AAC `.mp4` (`640x360` for 16:9, `640x480` for 4:3, native frame rate, 48 kHz stereo audio).
   - **TV Shows** support adding episodes in batches (for example `E01-E05`, then `E06-E10` later) by picking the existing show from the **Show Name** dropdown—cover art and the next episode number fill in automatically.
   - **Music** and **Story** automatically normalize track loudness (`dynaudnorm`), with **Story** enabling audiobook resume and sequential chapter playback.
3. Click **Save to Library** to store a self-contained `.zip` bundle in your Library Folder (`Games/`, `Movies/`, `TV Shows/`, or `Music/`).

## Step 2: Send to Handheld (Load Any SD Card)

1. Insert a KiddOS SD card with the expected RETROPIXEL, STORAGE, and GAMES layout, then click **Scan for SD Card**. Linux ignores loop-backed image templates; cards with duplicate GAMES labels are withheld as ambiguous.
2. Click items in **Games** (with optional **System** filter), **Movies**, **TV Shows**, or **Music** to select or unselect them.
3. Optionally check **Clear old media first** when rotating a spare SD card (this removes old media while keeping `.kiddos` system files and `STORAGE` saves/settings intact).
4. Click **Send Selected to SD Card**.

## Step 3: Update Handheld OS (In-Place Upgrade)

1. Insert an existing KiddOS SD card and open **Step 3: Update Handheld OS**.
2. Select your built `kiddos-os.img` file.
3. Click **Update KiddOS OS on SD Card**.
   - By default, all game saves, TV/movie resume positions, Parent Center PIN, and settings are backed up to `~/KiddOS-Backups/` first.
   - Only the OS partition (`RETROPIXEL`) and `.kiddos/` runtime binaries are updated; all movies, TV shows, music, games, saves, and resume positions remain intact.
