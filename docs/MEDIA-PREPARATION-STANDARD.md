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
- **Keep resolutions within `640x480`:** `640x360` (16:9) and `640x480` (4:3)
  decode effortlessly at full frame rate on Cortex-A35, minimize `--vo=sdl`
  scaling overhead, preserve battery, and keep file sizes compact.
- **Match 48 kHz stereo audio:** Encoding directly to 48 kHz stereo AAC-LC
  avoids live multi-channel downmixing and sample-rate conversion.

## GUI converter tool

Run the included cross-platform Tkinter converter (`tools/kiddos_video_converter.py`)
to batch-convert movies and TV season folders with automatic English audio
track selection and non-overwriting output:

    python3 tools/kiddos_video_converter.py

## Video standard (Movies & TV Shows)

| Parameter | Target |
| --- | --- |
| Container | `.mp4` (`-movflags +faststart` for instant seeking) |
| Video codec | H.264 (`libx264`), `yuv420p` (8-bit), Main profile, Level `3.1` |
| Resolution | Fit within `640x480` without stretching or upscaling (`640x360` for 16:9, `640x480` for 4:3) |
| Frame rate | Preserve source frame rate (`23.976`, `24`, `25`, `29.97`, or `30` fps) |
| Video bitrate / CRF | `-crf 20` with `-maxrate 1500k -bufsize 3000k` |
| Audio codec | AAC-LC (`aac`), Stereo (`2` channels), `48000 Hz`, `128k` |

### `ffmpeg` CLI equivalent

    ffmpeg -i "input.mkv"       -map 0:V:0 -map 0:a:0?       -vf "scale='min(640,iw)':'min(480,ih)':force_original_aspect_ratio=decrease,scale=trunc(iw/2)*2:trunc(ih/2)*2,setsar=1"       -c:v libx264 -profile:v main -level:v 3.1 -pix_fmt yuv420p       -preset fast -crf 20 -maxrate 1500k -bufsize 3000k       -c:a aac -profile:a aac_low -ac 2 -ar 48000 -b:a 128k       -sn -dn -map_chapters -1 -movflags +faststart       "output.mp4"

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
