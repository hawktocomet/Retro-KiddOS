#!/usr/bin/env bash
set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
source_dir="$(cd -- "$script_dir/.." && pwd)"
launch_arguments="$source_dir/services/MpvLaunchArguments.hpp"

check_launcher() {
    local name="$1"
    local path="$2"

    if [[ "$name" == Movie* ]]; then
        grep -Fq 'movieMpvLaunchArguments(' "$path" || {
            echo "FAIL: $name must use the shared tested movie argument builder"
            return 1
        }
    else
        grep -Fq 'tvMpvLaunchArguments(' "$path" || {
            echo "FAIL: $name must use the shared tested TV argument builder"
            return 1
        }
    fi
    grep -Fq 'MpvLaunchArguments.hpp' "$path" || {
        echo "FAIL: $name must include the shared MPV argument builder"
        return 1
    }
    grep -Fq 'mpvCommandForMediaPlaybackAction' "$path" || {
        echo "FAIL: $name must retain pause and seek controls through evdev"
        return 1
    }
    grep -Fq 'videoOverlay.poll' "$path" || {
        echo "FAIL: $name must service the shared KiddOS video overlay"
        return 1
    }
    grep -Fq 'videoOverlay.activity' "$path" || {
        echo "FAIL: $name must reveal the shared overlay during playback controls"
        return 1
    }
    if grep -Fq '"--osd-bar-' "$path"; then
        echo "FAIL: $name must not show MPV's generic seek bar"
        return 1
    fi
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

for option in '"--vo=sdl"' '"--audio-device=alsa/kiddos_guard"' \
              '"--save-position-on-quit=yes"' '"--resume-playback=yes"' \
              '"--stop-playback-on-init-failure=yes"' '"--input-gamepad=no"' \
              '"--osd-font=Cabin"'; do
    grep -Fq "$option" "$launch_arguments" || {
        echo "FAIL: shared generated MPV arguments are missing $option"
        exit 1
    }
done
if grep -Fq 'sub-fonts-dir' "$launch_arguments" || \
   grep -Fq 'sub-fonts-dir' "$source_dir/services/MovieLauncher.cpp" || \
   grep -Fq 'sub-fonts-dir' "$source_dir/services/TVShowLauncher.cpp"; then
    echo "FAIL: launch arguments must not use the unsupported sub-fonts-dir option"
    exit 1
fi

grep -Fq 'R"({"command":["seek",-10]})"' \
    "$source_dir/services/MediaPlaybackGamepad.hpp" || {
    echo "FAIL: backward IPC seeks must use MPV's seek command"
    exit 1
}
grep -Fq 'R"({"command":["seek",10]})"' \
    "$source_dir/services/MediaPlaybackGamepad.hpp" || {
    echo "FAIL: forward IPC seeks must use MPV's seek command"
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
