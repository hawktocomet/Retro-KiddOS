#!/usr/bin/env bash
set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
source_dir="$(cd -- "$script_dir/.." && pwd)"

check_launcher() {
    local name="$1"
    local path="$2"

    grep -Fq '"--vo=sdl"' "$path" || {
        echo "FAIL: $name must select the validated SDL video output"
        return 1
    }
    if grep -Fq '"--vo=drm"' "$path"; then
        echo "FAIL: $name reverted to the output backend that dropped frames"
        return 1
    fi
    grep -Fq '"--audio-device=alsa/kiddos_guard"' "$path" || {
        echo "FAIL: $name must retain the KiddOS guarded ALSA device"
        return 1
    }
    grep -Fq '/storage/.config/kiddos/alsa-output.conf' "$path" || {
        echo "FAIL: $name must retain the KiddOS guarded ALSA configuration"
        return 1
    }
    grep -Fq '"--save-position-on-quit=yes"' "$path" || {
        echo "FAIL: $name must keep playback-position saving"
        return 1
    }
    grep -Fq '"--resume-playback=yes"' "$path" || {
        echo "FAIL: $name must keep playback resume enabled"
        return 1
    }
    grep -Fq '"--stop-playback-on-init-failure=yes"' "$path" || {
        echo "FAIL: $name must stop instead of skipping after player initialization failure"
        return 1
    }
    grep -Fq '"--input-gamepad=no"' "$path" || {
        echo "FAIL: $name must avoid MPV's conflicting SDL gamepad input module"
        return 1
    }
    if grep -Fq '"--input-gamepad=yes"' "$path"; then
        echo "FAIL: $name re-enables the SDL events conflict"
        return 1
    fi
    grep -Fq 'mpvCommandForMediaPlaybackAction' "$path" || {
        echo "FAIL: $name must retain pause and seek controls through evdev"
        return 1
    }
    grep -Fq 'pauseOverlay.poll' "$path" || {
        echo "FAIL: $name must service the MPV pause-property overlay"
        return 1
    }
    grep -Fq '"--osd-bar-align-y=0.8"' "$path" || {
        echo "FAIL: $name must place the seek bar near 90% screen height"
        return 1
    }
    grep -Fq '"--osd-bar-w=80"' "$path" || {
        echo "FAIL: $name must keep comfortable seek-bar side margins"
        return 1
    }
    grep -Fq 'repeatIfDue' "$path" || {
        echo "FAIL: $name must support controlled hold-to-seek"
        return 1
    }
    if grep -Fq 'paused = !paused' "$path"; then
        echo "FAIL: $name must not infer MPV state from a button press"
        return 1
    fi
    echo "PASS: $name uses SDL video, guarded audio, resume, safe init failure, and evdev controls"
}

grep -Fq '"osd-bar","seek",-10' \
    "$source_dir/services/MediaPlaybackGamepad.hpp" || {
    echo "FAIL: backward IPC seeks must show the temporary OSD progress bar"
    exit 1
}
grep -Fq '"osd-bar","seek",10' \
    "$source_dir/services/MediaPlaybackGamepad.hpp" || {
    echo "FAIL: forward IPC seeks must show the temporary OSD progress bar"
    exit 1
}

check_launcher MovieLauncher.cpp "$source_dir/services/MovieLauncher.cpp"
check_launcher TVShowLauncher.cpp "$source_dir/services/TVShowLauncher.cpp"
bash "$script_dir/run-movie-watch-later-directory-tests.sh"

grep -Fq 'ensureMovieWatchLaterDirectory(WATCH_DIR' \
    "$source_dir/services/MovieLauncher.cpp" || {
    echo "FAIL: Movies must create and validate their watch-later directory before playback"
    exit 1
}
grep -Fq 'KiddOS: cannot create movie watch-later directory' \
    "$source_dir/services/MovieLauncher.cpp" || {
    echo "FAIL: Movies must explain when resume storage cannot be prepared"
    exit 1
}

grep -Fq 'playerFailedBeforeCleanup' "$source_dir/services/TVShowLauncher.cpp" || {
    echo "FAIL: TV initialization failures must be distinguished from natural completion"
    exit 1
}
grep -Fq 'return !playbackFailed;' "$source_dir/services/TVShowLauncher.cpp" || {
    echo "FAIL: a failed TV player initialization must return to Home"
    exit 1
}
echo "PASS: TV initialization failure is reported without advancing the show"
