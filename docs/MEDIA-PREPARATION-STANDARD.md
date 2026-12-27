# KiddOS Media Preparation Standard

This document defines the recommended video, audio, and artwork encoding
targets for smooth, full-frame-rate playback and long battery life on the
FunnyPlaying Retro Pixel Pocket (`RK3326` quad-core Cortex-A35, `720x720` IPS
panel).

## Why encoding targets matter on RK3326

`kiddos-ui` invokes `mpv` with `--no-config --vo=sdl --audio-samplerate=48000
--audio-channels=stereo` (`device/working-ui/services/MpvLaunchArguments.hpp`).
Because video decoding and scaling run on the Cortex-A35 CPU cores:

- **Avoid HEVC (H.265), VP9, AV1, and 10-bit H.264 (`yuv420p10le`):** These
  exceed real-time CPU decoding headroom on RK3326 and drop frames.
- **Avoid 1080p/4K files:** The physical display is `720x720`; resolutions
  wider than `720px` waste CPU cycles downscaling in `--vo=sdl` and drain
  battery faster.
- **Match 48 kHz stereo audio:** Encoding directly to 48 kHz stereo AAC avoids
  live multi-channel downmixing and sample-rate conversion.

## Video standard (Movies & TV Shows)

| Parameter | Target |
| --- | --- |
| Container | `.mp4` (`-movflags +faststart` for instant seeking) |
| Video codec | H.264 (`libx264`), `yuv420p` (8-bit), Main or High profile, Level `3.1` |
| Resolution | Fit within `720x720` without upscaling (`720x404` for 16:9, `720x540` for 4:3) |
| Frame rate | Preserve source frame rate (`23.976`, `24`, `25`, `29.97`, or `30` fps) |
| Video bitrate / CRF | `-crf 21` with `-maxrate 1800k -bufsize 3600k` |
| Audio codec | AAC-LC (`aac`), Stereo (`2` channels), `48000 Hz`, `128k`–`160k` |

### `ffmpeg` command for Movies & TV Episodes

Convert any source video to full-frame-rate handheld `.mp4` (automatically
preserving aspect ratio, keeping even dimensions, never upscaling smaller
sources, and burning in soft subtitles only if needed):

    ffmpeg -i "input.mkv"       -vf "scale='min(720,iw)':'min(720,ih)':force_original_aspect_ratio=decrease,scale=trunc(iw/2)*2:trunc(ih/2)*2"       -c:v libx264 -profile:v high -level 3.1 -pix_fmt yuv420p       -preset slow -crf 21 -maxrate 1800k -bufsize 3600k       -c:a aac -ac 2 -ar 48000 -b:a 128k       -movflags +faststart       "output.mp4"

### Batch convert a TV Season folder

    mkdir -p converted
    for f in *.mkv *.mp4 *.avi; do
      [ -f "$f" ] || continue
      ffmpeg -i "$f"         -vf "scale='min(720,iw)':'min(720,ih)':force_original_aspect_ratio=decrease,scale=trunc(iw/2)*2:trunc(ih/2)*2"         -c:v libx264 -profile:v high -level 3.1 -pix_fmt yuv420p         -preset slow -crf 21 -maxrate 1800k -bufsize 3600k         -c:a aac -ac 2 -ar 48000 -b:a 128k         -movflags +faststart         "converted/${f%.*}.mp4"
    done

## Audio standard (Music & Story Playlists)

| Use case | Format | Settings |
| --- | --- | --- |
| Music playlists | `.mp3` or `.m4a` (AAC) | Stereo, `44100 Hz` or `48000 Hz`, `192k`–`256k` |
| Audiobooks / Stories | `.mp3` or `.m4a` (AAC) | Mono or Stereo, `44100 Hz` or `48000 Hz`, `96k`–`128k` |

## Cover & Poster artwork standard

- **Max dimensions:** `720px` on the longest edge (never upscale smaller art).
- **Formats:** `.png` or `.jpg` (baseline JPEG; avoid progressive JPEGs).
- **Naming:** See [`SD-CARD-DATA-CONTRACT-v1.md`](SD-CARD-DATA-CONTRACT-v1.md)
  for exact per-category filenames (`cover.jpg`, `poster.jpg`, `<stem>.png`).
