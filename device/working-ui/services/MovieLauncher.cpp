// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include <cstdlib>

#include "MovieLauncher.hpp"
#include "MediaPlaybackGamepad.hpp"
#include "VideoPlaybackOverlay.hpp"
#include "MovieWatchLaterDirectory.hpp"

#include <cstdio>
#include <cstring>
#include <cerrno>
#include <chrono>
#include <dirent.h>
#include <filesystem>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <signal.h>
#include <string>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

namespace KiddosServices {
namespace {

constexpr const char* WATCH_DIR = "/storage/.config/kiddos/movie-watch-later";

bool mpvCommand(const std::string& path, const std::string& command,
                std::string* response = nullptr) {
    const int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return false;
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    if (path.size() >= sizeof(address.sun_path)) {
        close(fd);
        return false;
    }
    std::strncpy(address.sun_path, path.c_str(), sizeof(address.sun_path) - 1);
    if (connect(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0) {
        close(fd);
        return false;
    }
    const std::string line = command + "\n";
    const ssize_t sent = send(fd, line.data(), line.size(), MSG_NOSIGNAL);
    if (sent == static_cast<ssize_t>(line.size()) && response) {
        response->clear();
        char buffer[1024];
        pollfd pfd{fd, POLLIN, 0};
        while (response->size() < 8192 && poll(&pfd, 1, 700) > 0 &&
               (pfd.revents & POLLIN)) {
            const ssize_t count = recv(fd, buffer, sizeof(buffer), 0);
            if (count <= 0) break;
            response->append(buffer, static_cast<std::size_t>(count));
            if (response->find('\n') != std::string::npos) break;
        }
    }
    close(fd);
    return sent == static_cast<ssize_t>(line.size());
}

void showHardwareNotice(const std::string& path,
                        const KiddosControl::Event& event) {
    std::string label;
    if (event.kind == KiddosControl::EventKind::Audio)
        label = event.muted ? "MUTED" : "VOLUME " + std::to_string(event.value) + "%";
    else if (event.kind == KiddosControl::EventKind::Brightness)
        label = "BRIGHTNESS " + std::to_string(event.value) + "%";
    if (label.empty()) return;
    const std::string json = "{\"command\":[\"show-text\",\"" + label +
        "\",1300]}";
    (void)mpvCommand(path, json);
}

int openGamepadEventDevice() {
    DIR* dir = opendir("/dev/input");
    if (!dir) {
        std::perror("KiddOS: cannot open /dev/input");
        return -1;
    }

    int result = -1;
    while (dirent* entry = readdir(dir)) {
        if (std::strncmp(entry->d_name, "event", 5) != 0)
            continue;

        const std::string path = std::string("/dev/input/") + entry->d_name;
        const int fd = open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0)
            continue;

        char name[256] = {};
        if (ioctl(fd, EVIOCGNAME(sizeof(name)), name) >= 0 &&
            std::strcmp(name, "GO-Super Gamepad") == 0) {
            result = fd;
            std::printf("KiddOS: monitoring movie exit buttons on %s\n",
                        path.c_str());
            break;
        }
        close(fd);
    }

    closedir(dir);
    if (result < 0)
        std::fprintf(stderr,
                     "KiddOS: gamepad event device unavailable; "
                     "movie will use normal mpv controls\n");
    return result;
}

} // namespace

bool launchMovie(const Movie& movie,
                 KiddosControl::HardwareControlChannel& controls) {
    if (movie.path.empty() || access(movie.path.c_str(), R_OK) != 0) {
        std::fprintf(stderr, "KiddOS: movie is missing or unreadable: %s\n",
                     movie.path.c_str());
        return false;
    }

    std::error_code watchLaterError;
    if (!ensureMovieWatchLaterDirectory(WATCH_DIR, watchLaterError)) {
        std::fprintf(stderr, "KiddOS: cannot create movie watch-later directory: %s\n",
                     watchLaterError ? watchLaterError.message().c_str()
                                     : "path is not a directory");
        return false;
    }

    // A separate evdev reader observes button events without grabbing them
    // from mpv or the rest of KiddOS.
    const int gamepadFd = openGamepadEventDevice();
    const std::string ipcPath = "/tmp/kiddos-movie-" +
        std::to_string(getpid()) + ".sock";
    const std::string watchLaterOption =
        std::string("--watch-later-directory=") + WATCH_DIR;
    VideoPresentationButton presentationButton;
    MpvVideoOverlay videoOverlay({movie.title, "MOVIE", movie.artwork, "MOVIE"});

    std::printf("KiddOS: playing %s\n", movie.title.c_str());
    std::fflush(stdout);

    const pid_t pid = fork();
    if (pid == 0) {
        if (gamepadFd >= 0)
            close(gamepadFd);
        if (setenv("ALSA_CONFIG_PATH",
                   "/storage/.config/kiddos/alsa-output.conf", 1) != 0)
            _exit(126);
        execl("/usr/bin/mpv", "mpv",
              "--no-config",
              "--volume=100", "--volume-max=100",
              "--vo=sdl",
              "--stop-playback-on-init-failure=yes",
              "--ao=alsa",
              "--audio-device=alsa/kiddos_guard",
              "--audio-format=s16", "--audio-samplerate=48000",
              "--audio-channels=stereo",
              "--fullscreen",
              "--video-aspect-override=-1", "--panscan=0",
              "--osd-font=Cabin",
              "--sub-fonts-dir=/storage/.config/emulationstation/themes/rp-pocket/art/fonts",
              "--input-gamepad=no",
              "--save-position-on-quit=yes",
              "--resume-playback=yes",
              watchLaterOption.c_str(),
              ("--input-ipc-server=" + ipcPath).c_str(),
              "--input-conf=/storage/.config/kiddos/mpv-input.conf",
              movie.path.c_str(),
              static_cast<char*>(nullptr));
        _exit(127);
    }
    if (pid < 0) {
        if (gamepadFd >= 0)
            close(gamepadFd);
        std::perror("Kiddos: fork for movie");
        return false;
    }

    bool selectDown = false;
    bool startDown = false;
    bool chordLatched = false;
    bool requestedExit = false;
    MediaPlaybackControls playbackControls;
    auto exitDeadline = std::chrono::steady_clock::time_point::max();
    int chordCount = 0;
    auto firstChord = std::chrono::steady_clock::time_point{};
    int status = 0;
    for (;;) {
        const pid_t waited = waitpid(pid, &status, WNOHANG);
        if (waited == pid)
            break;
        if (waited < 0) {
            if (errno == EINTR)
                continue;
            if (gamepadFd >= 0)
                close(gamepadFd);
            std::perror("Kiddos: wait for movie");
            return false;
        }

        (void)videoOverlay.poll(ipcPath, MpvVideoOverlay::Clock::now());

        KiddosControl::Event controlEvent;
        while (controls.receive(controlEvent)) {
            if (controlEvent.kind == KiddosControl::EventKind::Home &&
                !requestedExit) {
                requestedExit = true;
                std::printf("KiddOS: Home gesture requested movie exit\n");
                if (!mpvCommand(ipcPath, R"({"command":["quit"]})"))
                    (void)kill(pid, SIGINT);
                exitDeadline = std::chrono::steady_clock::now() +
                               std::chrono::seconds(10);
            } else {
                showHardwareNotice(ipcPath, controlEvent);
            }
        }
        if (requestedExit && std::chrono::steady_clock::now() >= exitDeadline) {
            (void)kill(pid, SIGTERM);
            exitDeadline = std::chrono::steady_clock::time_point::max();
        }

        pollfd pfd{};
        pfd.fd = gamepadFd;
        pfd.events = POLLIN;
        const int pollResult = poll(gamepadFd >= 0 ? &pfd : nullptr,
                                    gamepadFd >= 0 ? 1 : 0, 50);
        if (pollResult < 0 && errno != EINTR)
            continue;
        if (gamepadFd >= 0 && pollResult > 0 && (pfd.revents & POLLIN)) {
            input_event event{};
            for (;;) {
                const ssize_t bytes = read(gamepadFd, &event, sizeof(event));
                if (bytes != static_cast<ssize_t>(sizeof(event)))
                    break;
                if (event.type != EV_KEY)
                    continue;

                const auto action = playbackControls.handleEvent(
                    event, MediaPlaybackControls::Clock::now());
                const auto now = MpvVideoOverlay::Clock::now();
                if (const char* command =
                        mpvCommandForMediaPlaybackAction(action)) {
                    videoOverlay.activity(now, playbackControls.hasHeldSeek());
                    if (action == MediaPlaybackAction::TogglePause) {
                        std::string commandResponse;
                        (void)mpvCommand(ipcPath, command, &commandResponse);
                    } else {
                        (void)mpvCommand(ipcPath, command);
                    }
                }

                if ((event.code == BTN_DPAD_LEFT ||
                     event.code == BTN_DPAD_RIGHT) && event.value == 0)
                    videoOverlay.activity(now, playbackControls.hasHeldSeek());
                if (presentationButton.handleEvent(event))
                    videoOverlay.cyclePresentation(now);

                if (event.code == BTN_TRIGGER_HAPPY1)
                    selectDown = event.value != 0;
                else if (event.code == BTN_TRIGGER_HAPPY2)
                    startDown = event.value != 0;
                else
                    continue;

                if (!selectDown && !startDown)
                    chordLatched = false;

                if (selectDown && startDown && !chordLatched) {
                    chordLatched = true;
                    const auto now = std::chrono::steady_clock::now();
                    if (chordCount == 0 ||
                        now - firstChord > std::chrono::milliseconds(1500)) {
                        chordCount = 1;
                        firstChord = now;
                        std::printf("KiddOS: Start+Select detected; press again to exit movie\n");
                        std::fflush(stdout);
                    } else {
                        requestedExit = true;
                        playbackControls.clearHeldSeek();
                        std::printf("KiddOS: confirmed double Start+Select; stopping movie\n");
                        std::fflush(stdout);
                        if (!mpvCommand(ipcPath, R"({"command":["quit"]})"))
                            (void)kill(pid, SIGINT);
                        exitDeadline = std::chrono::steady_clock::now() +
                                       std::chrono::seconds(10);
                        break;
                    }
                }
            }
        }
        if (const char* command = mpvCommandForMediaPlaybackAction(
                playbackControls.repeatIfDue(
                    MediaPlaybackControls::Clock::now()))) {
            videoOverlay.activity(MpvVideoOverlay::Clock::now(), true);
            (void)mpvCommand(ipcPath, command);
        }
        if (requestedExit)
            continue;
    }

    playbackControls.clearHeldSeek();
    videoOverlay.clear();
    if (gamepadFd >= 0)
        close(gamepadFd);
    (void)unlink(ipcPath.c_str());

    if (requestedExit) {
        std::printf("KiddOS: movie closed by Start+Select; returning to library\n");
        std::fflush(stdout);
        return true;
    }

    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        std::fprintf(stderr, "KiddOS: movie player exited with status %d\n",
                     status);
        return false;
    }

    std::printf("KiddOS: movie ended; returning to library\n");
    std::fflush(stdout);
    return true;
}

} // namespace KiddosServices
