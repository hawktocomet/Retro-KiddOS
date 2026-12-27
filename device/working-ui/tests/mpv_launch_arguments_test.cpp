#include "../services/MpvLaunchArguments.hpp"

#include <cassert>
#include <iostream>
#include <string>
#include <vector>

using KiddosServices::movieMpvLaunchArguments;
using KiddosServices::tvMpvLaunchArguments;

static int countArgument(const std::vector<std::string>& arguments,
                         const std::string& expected) {
    int count = 0;
    for (const auto& argument : arguments)
        if (argument == expected) ++count;
    return count;
}

int main(int argc, char** argv) {
    const auto movie = movieMpvLaunchArguments(
        "/storage/roms/movies/Totoro.mp4",
        "/tmp/kiddos-movie-compat.sock",
        "/storage/.config/kiddos/movie-watch-later");
    const auto tv = tvMpvLaunchArguments(
        "/tmp/kiddos-tv-compat.m3u",
        "/tmp/kiddos-tv-compat.sock", 0);
    const auto stretchMovie = movieMpvLaunchArguments(
        "/storage/roms/movies/Totoro.mp4", "/tmp/movie-stretch.sock",
        "/storage/.config/kiddos/movie-watch-later",
        KiddosDisplay::Scaling::Stretch);
    const auto stretchTv = tvMpvLaunchArguments(
        "/tmp/tv-stretch.m3u", "/tmp/tv-stretch.sock", 0,
        KiddosDisplay::Scaling::Stretch);

    const std::vector<std::string> expectedMovie = {
        "--no-config", "--volume=100", "--volume-max=100", "--vo=sdl",
        "--stop-playback-on-init-failure=yes", "--ao=alsa",
        "--audio-device=alsa/kiddos_guard", "--audio-format=s16",
        "--audio-samplerate=48000", "--audio-channels=stereo",
        "--af=lavfi=[dynaudnorm=f=150:g=15:p=0.9]", "--fullscreen",
        "--video-aspect-override=-1", "--panscan=0", "--osd-font=Cabin",
        "--input-gamepad=no", "--save-position-on-quit=yes",
        "--resume-playback=yes",
        "--watch-later-directory=/storage/.config/kiddos/movie-watch-later",
        "--input-ipc-server=/tmp/kiddos-movie-compat.sock",
        "--input-conf=/storage/.config/kiddos/mpv-input.conf",
        "/storage/roms/movies/Totoro.mp4",
    };
    const std::vector<std::string> expectedTv = {
        "--no-config", "--volume=100", "--volume-max=100", "--vo=sdl",
        "--stop-playback-on-init-failure=yes", "--ao=alsa",
        "--audio-device=alsa/kiddos_guard", "--audio-format=s16",
        "--audio-samplerate=48000", "--audio-channels=stereo",
        "--af=lavfi=[dynaudnorm=f=150:g=15:p=0.9]", "--fullscreen",
        "--video-aspect-override=-1", "--panscan=0", "--osd-font=Cabin",
        "--input-gamepad=no",
        "--input-conf=/storage/.config/kiddos/mpv-input.conf",
        "--save-position-on-quit=yes", "--resume-playback=yes",
        "--watch-later-directory=/storage/.config/kiddos/tv-watch-later",
        "--input-ipc-server=/tmp/kiddos-tv-compat.sock",
        "--playlist-start=0", "--playlist=/tmp/kiddos-tv-compat.m3u",
    };
    assert(movie == expectedMovie);
    assert(tv == expectedTv);
    for (const auto* arguments : {&movie, &tv}) {
        assert(countArgument(*arguments, "--video-aspect-override=-1") == 1);
        assert(countArgument(*arguments, "--panscan=0") == 1);
    }
    for (const auto* arguments : {&stretchMovie, &stretchTv}) {
        assert(countArgument(*arguments, "--video-aspect-override=1.0") == 1);
        assert(countArgument(*arguments, "--panscan=0") == 1);
        assert(countArgument(*arguments, "--video-aspect-override=-1") == 0);
    }
    for (const auto* arguments : {&movie, &tv}) {
        for (const auto& argument : *arguments) {
            assert(argument.find("sub-fonts-dir") == std::string::npos);
            assert(argument.find("emulationstation/themes") == std::string::npos);
        }
    }

    if (argc == 2 && std::string(argv[1]) == "--emit-arguments") {
        std::cout << "MOVIE\n";
        for (const auto& argument : movie) std::cout << argument << '\n';
        std::cout << "TV\n";
        for (const auto& argument : tv) std::cout << argument << '\n';
        return 0;
    }
    assert(argc == 1);
    std::cout << "PASS: complete movie and TV MPV argument vectors\n";
}
