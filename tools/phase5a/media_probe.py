from pathlib import Path
import json
import subprocess
import sys
from tempfile import TemporaryDirectory
from time import perf_counter


def run(binary, *args, capture=False):
    return subprocess.run(
        [str(binary), *map(str, args)], check=True, timeout=90,
        capture_output=capture, text=True,
    ).stdout


def main():
    ffmpeg = Path(sys.argv[1]).resolve(strict=True)
    ffprobe = ffmpeg.with_name("ffprobe.exe")
    print(run(ffmpeg, "-version", capture=True).splitlines()[0])
    print(run(ffprobe, "-version", capture=True).splitlines()[0])

    with TemporaryDirectory(prefix="phase5a media ") as temporary:
        root = Path(temporary)
        source = root / "fixture.mkv"
        run(ffmpeg, "-v", "error", "-f", "lavfi", "-i",
            "testsrc2=size=960x540:rate=30", "-f", "lavfi", "-i",
            "sine=frequency=440:sample_rate=48000", "-t", 10,
            "-c:v", "ffv1", "-c:a", "pcm_s16le", source)
        print(f"source: {source.stat().st_size} bytes")
        video = ["-vf", "scale=640:360,setsar=1", "-profile:v", "main",
                 "-level:v", "3.1", "-g", 60, "-bf", 0]
        audio = ["-c:a", "aac", "-b:a", "128k", "-ac", 2]

        def prepare(name, input_file, options, expected):
            target = root / name
            started = perf_counter()
            run(ffmpeg, "-v", "error", "-nostdin", "-i", input_file,
                *options, target)
            elapsed = perf_counter() - started
            info = json.loads(run(ffprobe, "-v", "error", "-show_streams",
                                  "-show_format", "-of", "json", target, capture=True))
            streams = info["streams"]
            assert [stream["codec_name"] for stream in streams] == expected
            assert abs(float(info["format"]["duration"]) - 10) < 0.1
            if expected[0] == "h264":
                stream = streams[0]
                assert (stream["width"], stream["height"]) == (640, 360)
                assert stream["display_aspect_ratio"] == "16:9"
                assert stream["pix_fmt"] == "yuv420p"
                assert stream["profile"] == "Main" and stream["level"] == 31
            if expected[-1] == "aac":
                assert streams[-1]["channels"] == 2
            run(ffmpeg, "-v", "error", "-xerror", "-i", target,
                "-map", "0:v?", "-map", "0:a?", "-f", "null", "-")
            print(f"{name}: {target.stat().st_size} bytes, {elapsed:.3f}s")
            return target

        software = prepare("software.mp4", source,
                           ["-c:v", "libx264", "-pix_fmt", "yuv420p", "-preset",
                            "fast", "-b:v", "1200k", *video, *audio], ["h264", "aac"])
        prepare("remux.mkv", software, ["-c", "copy"], ["h264", "aac"])
        prepare("audio.m4a", source, ["-vn", *audio], ["aac"])
        try:
            prepare("amf.mp4", source, ["-c:v", "h264_amf", "-pix_fmt", "nv12",
                    "-rc", "cbr", "-b:v", "1200k", *video, *audio], ["h264", "aac"])
        except (subprocess.SubprocessError, AssertionError) as error:
            print(f"AMF unavailable or output validation failed: {error}")
            return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
