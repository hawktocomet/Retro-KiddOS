"""Automatic candidate-profile preparation with immutable cached outputs."""
from dataclasses import dataclass
from fractions import Fraction
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
from time import monotonic
from uuid import uuid4

from .artwork import store_image
from .errors import OperationCancelled
from .library import digest
from .metadata import release_cover_url

PROFILE = "candidate-avc-main31-640-aac-v1"
MP4 = {".mp4", ".m4v"}
NO_WINDOW = getattr(subprocess, "CREATE_NO_WINDOW", 0)
INPUT_OPTIONS = ["-protocol_whitelist", "file,pipe", "-format_whitelist",
                 "mov,matroska,avi,mpegts,mpeg,mpegvideo,mp3,aac,flac,ogg,wav,asf,aiff"]


@dataclass(frozen=True)
class Choice:
    mode: str
    suffix: str
    video: dict | None
    audio: dict | None


def pick(streams, accept):
    candidates = [stream for stream in streams if accept(stream)]
    return next((stream for stream in candidates if stream.get("disposition", {}).get("default")),
                candidates[0] if candidates else None)


def rate(text):
    try:
        return Fraction(text)
    except (ValueError, ZeroDivisionError, TypeError):
        return Fraction(0)


def rotation(stream):
    for side in stream.get("side_data_list", []):
        if "rotation" in side:
            return side["rotation"]
    return int(stream.get("tags", {}).get("rotate", 0))


def compatible_video(stream):
    return (
        stream.get("codec_name") == "h264"
        and stream.get("profile") in {"Baseline", "Constrained Baseline", "Main"}
        and 0 < stream.get("level", 0) <= 31
        and stream.get("pix_fmt") == "yuv420p"
        and 0 < stream.get("width", 0) <= 640
        and 0 < stream.get("height", 0) <= 640
        and all(stream.get(key, 0) % 2 == 0 for key in ("width", "height"))
        and all(0 < rate(stream.get(key)) <= 30 for key in ("avg_frame_rate", "r_frame_rate"))
        and stream.get("sample_aspect_ratio") in {"1:1", "N/A", None}
        and stream.get("field_order") in {"progressive", None}
        and not rotation(stream)
        and stream.get("color_transfer") not in {"smpte2084", "arib-std-b67"}
        and 0 < int(stream.get("bit_rate", 0)) <= 2_500_000
    )


def compatible_audio(stream):
    return (stream is None or (
        stream.get("codec_name") == "aac" and stream.get("profile") == "LC"
        and 1 <= stream.get("channels", 0) <= 2
        and stream.get("sample_rate") in {"44100", "48000"}
    ))


def choose(kind, suffix, info):
    streams = info["streams"]
    format_name = info["format"]["format_name"]
    video = pick(streams, lambda s: s["codec_type"] == "video"
                 and not s.get("disposition", {}).get("attached_pic"))
    audio = pick(streams, lambda s: s["codec_type"] == "audio")
    if kind == "track":
        if not audio:
            raise ValueError("No readable audio stream")
        mp3 = suffix == ".mp3" and format_name == "mp3" and audio["codec_name"] == "mp3"
        mp3 = mp3 and 1 <= audio.get("channels", 0) <= 2 and audio.get("sample_rate") in {"44100", "48000"}
        m4a = suffix == ".m4a" and "mp4" in format_name and compatible_audio(audio)
        if (mp3 or m4a) and not video and sum(s["codec_type"] == "audio" for s in streams) == 1:
            return Choice("direct", suffix, None, audio)
        if compatible_audio(audio):
            return Choice("remux", ".m4a", None, audio)
        return Choice("audio", ".m4a", None, audio)
    if not video:
        raise ValueError("No readable picture stream")
    if video.get("color_transfer") in {"smpte2084", "arib-std-b67"}:
        raise ValueError("HDR preparation is unavailable. Import an SDR version.")
    if rotation(video) % 90:
        raise ValueError("Unsupported non-right-angle video rotation")
    if not compatible_video(video):
        return Choice("video", ".mp4", video, audio)
    if not compatible_audio(audio):
        return Choice("audio", ".mp4", video, audio)
    if suffix in MP4 and "mp4" in format_name and len(streams) == 1 + bool(audio):
        return Choice("direct", suffix, video, audio)
    return Choice("remux", ".mp4", video, audio)


def duration(info):
    try:
        seconds = float(info["format"]["duration"])
    except (KeyError, ValueError, TypeError) as error:
        raise ValueError("Media duration is unavailable") from error
    if not 0 < seconds <= 24 * 3600:
        raise ValueError("Media duration is invalid or exceeds 24 hours")
    return seconds


class Processor:
    def __init__(self, ffmpeg=None, ffprobe=None):
        local = Path(__file__).resolve().parents[1]
        bundle = Path(getattr(sys, "_MEIPASS", local)) / "ffmpeg"
        suffix = ".exe" if os.name == "nt" else ""
        bundled_ffmpeg = bundle / f"ffmpeg{suffix}"
        bundled_ffprobe = bundle / f"ffprobe{suffix}"
        ffmpeg_candidate = (ffmpeg or (bundled_ffmpeg if bundled_ffmpeg.is_file() else None)
                            or shutil.which("ffmpeg") or shutil.which("ffmpeg.exe"))
        ffprobe_candidate = (ffprobe or (bundled_ffprobe if bundled_ffprobe.is_file() else None)
                             or shutil.which("ffprobe") or shutil.which("ffprobe.exe"))
        self.ffmpeg = Path(ffmpeg_candidate).resolve() if ffmpeg_candidate else None
        if ffprobe_candidate:
            self.ffprobe = Path(ffprobe_candidate).resolve()
        elif self.ffmpeg:
            self.ffprobe = self.ffmpeg.with_name("ffprobe" + self.ffmpeg.suffix)
        else:
            self.ffprobe = None
        self.cancelled = lambda: False

    def run(self, program, args, timeout):
        binary = self.ffmpeg if program == "ffmpeg" else self.ffprobe
        if not binary:
            raise ValueError("FFmpeg is missing. Use the packaged application or install FFmpeg and FFprobe.")
        process = subprocess.Popen([str(binary), *map(str, args)], stdin=subprocess.DEVNULL,
                                   stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                   text=True, encoding="utf-8", errors="replace",
                                   creationflags=NO_WINDOW)
        deadline = monotonic() + timeout
        while True:
            if self.cancelled():
                process.terminate()
                try:
                    process.communicate(timeout=5)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.communicate()
                raise OperationCancelled("Preparation was stopped. The original file is unchanged.")
            remaining = deadline - monotonic()
            if remaining <= 0:
                process.kill()
                _, stderr = process.communicate()
                raise ValueError(f"{program} timed out: {stderr.strip()[-750:]}")
            try:
                stdout, stderr = process.communicate(timeout=min(0.2, remaining))
            except subprocess.TimeoutExpired:
                continue
            if process.returncode:
                raise ValueError(f"{program}: {stderr.strip()[-750:]}")
            return stdout

    def probe(self, path):
        data = json.loads(self.run("ffprobe", ["-v", "error", *INPUT_OPTIONS, "-show_format",
                               "-show_streams", "-of", "json", path], 60))
        duration(data)
        return data

    def local_track_metadata(self, library, item_id, path, info):
        row = library.item(item_id)
        tags = {key.casefold(): value for key, value in info["format"].get("tags", {}).items()}
        album = str(tags.get("album", "")).strip()[:200]
        artist = str(tags.get("album_artist") or tags.get("artist") or "").strip()[:200]
        release_url = release_cover_url(tags)
        album_mbid = release_url.split("/release/", 1)[-1].split("/", 1)[0] if release_url else ""
        if album or artist or album_mbid:
            library.execute("UPDATE item SET album=?,artist=?,album_mbid=? WHERE id=?",
                            (album or None, artist or None, album_mbid or None, item_id))
        if not row["profile"] and row["title"] == path.stem and tags.get("title", "").strip():
            library.execute("UPDATE item SET title=? WHERE id=?", (tags["title"][:200].strip(), item_id))
        if row["artwork"]:
            return
        cover = pick(info["streams"], lambda stream: stream["codec_type"] == "video"
                     and stream.get("disposition", {}).get("attached_pic")
                     and stream.get("codec_name") in {"mjpeg", "png"}
                     and 0 < stream.get("width", 0) * stream.get("height", 0) <= 40_000_000)
        if not cover:
            return
        temporary = library.temp / f"embedded-{uuid4().hex}.png"
        try:
            self.run("ffmpeg", ["-v", "error", *INPUT_OPTIONS, "-i", path, "-map", f'0:{cover["index"]}',
                                "-frames:v", "1", "-vf",
                                "scale=w='min(iw,1024)':h='min(ih,1024)':force_original_aspect_ratio=decrease",
                                "-update", "1", temporary], 30)
            store_image(library, item_id, temporary, "Embedded track artwork")
        except (OSError, ValueError) as error:
            library.log("Artwork", f"Embedded picture could not be read: {error}")
        finally:
            temporary.unlink(missing_ok=True)

    def options(self, choice):
        args = ["-map_metadata", "-1", "-map_chapters", "-1"]
        if choice.video:
            args += ["-map", f'0:{choice.video["index"]}']
            if choice.mode == "video":
                filters = []
                if choice.video.get("field_order") not in {None, "progressive"}:
                    filters.append("bwdif=mode=send_frame")
                filters += ["scale=w='min(iw,640)':h='min(ih,640)':"
                            "force_original_aspect_ratio=decrease:force_divisible_by=2:reset_sar=1"]
                if any(rate(choice.video.get(key)) > 30 for key in ("avg_frame_rate", "r_frame_rate")):
                    filters.append("fps=30")
                args += ["-vf", ",".join(filters), "-c:v", "libx264", "-pix_fmt", "yuv420p",
                         "-profile:v", "main", "-level:v", "3.1", "-preset", "fast",
                         "-crf", "21", "-maxrate", "1500k", "-bufsize", "3000k", "-g", "60", "-bf", "0"]
            else:
                args += ["-c:v", "copy"]
        if choice.audio:
            args += ["-map", f'0:{choice.audio["index"]}']
            if not compatible_audio(choice.audio):
                args += ["-c:a", "aac", "-profile:a", "aac_low", "-ar", "48000", "-ac", "2", "-b:a", "128k"]
            else:
                args += ["-c:a", "copy"]
        return args + ["-movflags", "+faststart"]

    def validate(self, target, kind, original, choice):
        actual = self.probe(target)
        if abs(duration(actual) - duration(original)) > max(0.5, duration(original) * 0.01):
            raise ValueError("Prepared duration differs from the source")
        if choose(kind, target.suffix, actual).mode != "direct":
            # VBR short clips can have very low reported bitrates. A file outside
            # the candidate contract must not be published.
            raise ValueError("Prepared streams do not meet the candidate profile")
        if choice.video:
            input_stream = choice.video
            expected = rate(input_stream.get("display_aspect_ratio", "").replace(":", "/"))
            if not expected:
                expected = Fraction(input_stream["width"], input_stream["height"])
            if rotation(input_stream) % 180:
                expected = 1 / expected
            output = pick(actual["streams"], lambda s: s["codec_type"] == "video")
            measured = Fraction(output["width"], output["height"])
            if abs(measured / expected - 1) > Fraction(3, 100):
                raise ValueError("Prepared video does not preserve the source proportions")
        self.run("ffmpeg", ["-v", "error", "-xerror", *INPUT_OPTIONS, "-i", target,
                           "-map", "0:v?", "-map", "0:a?", "-f", "null", "-"], 7200)

    def prepare(self, library, item_id):
        row = library.item(item_id)
        path = Path(row["source"])
        library.execute("UPDATE item SET status='working',detail='' WHERE id=?", (item_id,))
        temporary = None
        try:
            source_hash = digest(path)
            info = self.probe(path)
            choice = choose(row["kind"], path.suffix.lower(), info)
            target = path
            if choice.mode != "direct":
                target = library.cache / f"{PROFILE}-{source_hash}-{choice.mode}{choice.suffix}"
                if not target.exists():
                    temporary = library.temp / f"prepare-{uuid4().hex}{choice.suffix}"
                    self.run("ffmpeg", ["-v", "error", "-xerror", "-nostdin", *INPUT_OPTIONS, "-i", path,
                                       *self.options(choice), temporary], 7200)
                    self.validate(temporary, row["kind"], info, choice)
                    if digest(path) != source_hash:
                        raise ValueError("Source changed while being prepared. Retry the item.")
                    with temporary.open("r+b") as verified:
                        os.fsync(verified.fileno())
                    temporary.rename(target)
                else:
                    trusted = library.rows(
                        "SELECT DISTINCT output_hash FROM item WHERE prepared=? AND output_hash IS NOT NULL",
                        (target.name,))
                    if trusted and {record["output_hash"] for record in trusted} != {digest(target)}:
                        raise ValueError("Cached output checksum mismatch. Inspect the library cache.")
                    self.validate(target, row["kind"], info, choice)
            else:
                self.validate(target, row["kind"], info, choice)
            output_hash = digest(target)
            if digest(path) != source_hash:
                raise ValueError("Source changed during validation. Retry the item.")
            if row["kind"] == "track":
                self.local_track_metadata(library, item_id, path, info)
            host = "Windows" if os.name == "nt" else "Linux" if sys.platform.startswith("linux") else sys.platform
            detail = (f"{choice.mode.capitalize()} verified with FFmpeg on {host}. "
                      "Handheld profile pending physical validation.")
            if target != path and target.stat().st_size > path.stat().st_size:
                detail += " Prepared output is larger than the original."
            if choice.video and len(info["streams"]) > 1 + bool(choice.audio):
                detail += " Preparation retains only the selected picture and audio tracks."
            library.execute("""UPDATE item SET prepared=?,fingerprint=?,output_hash=?,profile=?,
                               status='candidate',detail=? WHERE id=?""",
                            (target.name if target != path else None, source_hash, output_hash,
                             PROFILE, detail, item_id))
        except OperationCancelled:
            library.execute("UPDATE item SET status='pending',detail='Preparation stopped. Retry when ready.' WHERE id=?",
                            (item_id,))
            raise
        except (OSError, ValueError, KeyError) as error:
            library.execute("UPDATE item SET status='error',detail=? WHERE id=?", (str(error), item_id))
            raise
        finally:
            if temporary is not None:
                temporary.unlink(missing_ok=True)
