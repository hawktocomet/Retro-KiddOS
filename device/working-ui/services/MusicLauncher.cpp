// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include <cstdlib>

#include "MusicLauncher.hpp"

#include <cerrno>
#include <cstdio>
#include <csignal>
#include <cstring>
#include <string>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

namespace KiddosServices {
namespace {
pid_t musicPid = -1;
bool paused = false;
std::string musicIpcPath;

bool sendMusicQuit() {
    if (musicIpcPath.empty()) return false;
    const int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return false;
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    if (musicIpcPath.size() >= sizeof(address.sun_path)) {
        close(fd);
        return false;
    }
    std::strncpy(address.sun_path, musicIpcPath.c_str(),
                 sizeof(address.sun_path) - 1);
    if (connect(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0) {
        close(fd);
        return false;
    }
    constexpr char command[] = "{\"command\":[\"quit\"]}\n";
    const ssize_t sent = send(fd, command, sizeof(command) - 1, MSG_NOSIGNAL);
    close(fd);
    return sent == static_cast<ssize_t>(sizeof(command) - 1);
}
}

bool launchMusic(const MusicTrack& track) {
    if (track.path.empty() || access(track.path.c_str(), R_OK) != 0) {
        std::fprintf(stderr, "KiddOS: music file missing or unreadable: %s\n",
                     track.path.c_str());
        return false;
    }

    const std::string ipcPath = "/tmp/kiddos-music-" +
        std::to_string(getpid()) + ".sock";
    (void)unlink(ipcPath.c_str());
    const pid_t pid = fork();
    if (pid == 0) {
        if (kill(getpid(), SIGSTOP) != 0) _exit(126);
        if (setenv("ALSA_CONFIG_PATH",
                   "/storage/.config/kiddos/alsa-output.conf", 1) != 0)
            _exit(126);
        execl("/usr/bin/mpv", "mpv", "--no-config",
              "--volume=100", "--volume-max=100",
              "--no-video", "--ao=alsa",
              "--audio-device=alsa/kiddos_guard",
              "--audio-format=s16", "--audio-samplerate=48000",
              "--audio-channels=stereo",
              ("--input-ipc-server=" + ipcPath).c_str(),
              track.path.c_str(), static_cast<char*>(nullptr));
        _exit(127);
    }

    if (pid < 0) {
        std::perror("KiddOS: music fork");
        return false;
    }

    int status = 0;
    pid_t result;
    do {
        result = waitpid(pid, &status, WUNTRACED);
    } while (result < 0 && errno == EINTR);

    if (result != pid || !WIFSTOPPED(status)) {
        kill(pid, SIGKILL);
        while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
        std::fprintf(stderr, "KiddOS: replacement music process failed to stop\n");
        return false;
    }

    stopMusic();

    if (kill(pid, SIGCONT) != 0) {
        std::perror("KiddOS: resume replacement music process");
        kill(pid, SIGKILL);
        while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
        return false;
    }

    musicPid = pid;
    musicIpcPath = ipcPath;
    paused = false;
    std::printf("KiddOS: now playing %s\n", track.title.c_str());
    std::fflush(stdout);
    return true;
}
void stopMusic() {
    if (musicPid <= 0) {
        paused = false;
        return;
    }

    const pid_t pid = musicPid;
    kill(pid, SIGCONT);
    if (!sendMusicQuit())
        (void)kill(pid, SIGINT);

    int status = 0;
    for (int attempt = 0; attempt < 100; ++attempt) {
        const pid_t result = waitpid(pid, &status, WNOHANG);
        if (result == pid || (result < 0 && errno == ECHILD))
            break;
        if (result < 0 && errno != EINTR)
            break;
        usleep(10000);
    }

    if (waitpid(pid, &status, WNOHANG) == 0) {
        (void)kill(pid, SIGTERM);
        for (int attempt = 0; attempt < 100; ++attempt) {
            const pid_t result = waitpid(pid, &status, WNOHANG);
            if (result == pid || (result < 0 && errno == ECHILD)) break;
            if (result < 0 && errno != EINTR) break;
            usleep(10000);
        }
        if (waitpid(pid, &status, WNOHANG) == 0) {
            (void)kill(pid, SIGKILL);
            while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
        }
    }

    musicPid = -1;
    paused = false;
    if (!musicIpcPath.empty()) (void)unlink(musicIpcPath.c_str());
    musicIpcPath.clear();
}

bool pauseMusic() {
    if (musicPid <= 0 || paused) return musicPid > 0;
    if (kill(musicPid, SIGSTOP) != 0) return false;
    paused = true;
    return true;
}

bool resumeMusic() {
    if (musicPid <= 0) return false;
    if (!paused) return true;
    if (kill(musicPid, SIGCONT) != 0) return false;
    paused = false;
    return true;
}

bool musicPaused() {
    return musicPid > 0 && paused;
}

bool musicPlaying() {
    if (musicPid <= 0) return false;

    int status = 0;
    const pid_t result = waitpid(musicPid, &status, WNOHANG);
    if (result == 0) return true;

    if (result == musicPid || (result < 0 && errno == ECHILD)) {
        musicPid = -1;
        paused = false;
        if (!musicIpcPath.empty()) (void)unlink(musicIpcPath.c_str());
        musicIpcPath.clear();
        return false;
    }

    return true;
}
}
