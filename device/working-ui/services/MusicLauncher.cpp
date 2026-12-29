// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include <cstdlib>

#include "MusicLauncher.hpp"

#include <cerrno>
#include <cmath>
#include <cstdio>
#include <csignal>
#include <cstring>
#include <string>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <poll.h>
#include <unistd.h>

namespace KiddosServices {
namespace {
pid_t musicPid = -1;
bool paused = false;
bool lastMusicExitWasNatural = false;
std::string musicIpcPath;
unsigned long nextRequestId = 1;

bool sendMusicCommand(const std::string& command,
                      std::string* response = nullptr) {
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
    const std::string line = command + "\n";
    const ssize_t sent = send(fd, line.data(), line.size(), MSG_NOSIGNAL);
    if (sent != static_cast<ssize_t>(line.size())) {
        close(fd);
        return false;
    }
    if (response) {
        response->clear();
        pollfd ready{fd, POLLIN, 0};
        if (poll(&ready, 1, 300) > 0 && (ready.revents & POLLIN)) {
            char buffer[2048];
            const ssize_t count = recv(fd, buffer, sizeof(buffer), 0);
            if (count > 0)
                response->assign(buffer, static_cast<std::size_t>(count));
        }
    }
    close(fd);
    return true;
}

bool requestProperty(const char* property, double& value) {
    const unsigned long request = nextRequestId++;
    const std::string command =
        std::string("{\"command\":[\"get_property\",\"" ) + property +
        "\"],\"request_id\":" + std::to_string(request) + "}";
    std::string response;
    if (!sendMusicCommand(command, &response)) return false;
    const std::size_t data = response.find("\"data\"");
    if (data == std::string::npos) return false;
    const std::size_t colon = response.find(':', data);
    if (colon == std::string::npos) return false;
    const char* begin = response.c_str() + colon + 1;
    while (*begin == ' ' || *begin == '\t') ++begin;
    if (*begin == 'n' || *begin == '"') return false;
    char* end = nullptr;
    const double parsed = std::strtod(begin, &end);
    if (end == begin || !std::isfinite(parsed) || parsed < 0.0) return false;
    value = parsed;
    return true;
}

void appendUtf8(std::string& output, unsigned int codepoint) {
    if (codepoint <= 0x7F) {
        output.push_back(static_cast<char>(codepoint));
    } else if (codepoint <= 0x7FF) {
        output.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
        output.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else if (codepoint <= 0xFFFF) {
        output.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
        output.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        output.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else {
        output.push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
        output.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
        output.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        output.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    }
}

bool requestStringProperty(const char* property, std::string& value) {
    const unsigned long request = nextRequestId++;
    const std::string command =
        std::string("{\"command\":[\"get_property\",\"") + property +
        "\"],\"request_id\":" + std::to_string(request) + "}";
    std::string response;
    if (!sendMusicCommand(command, &response)) return false;
    const std::size_t data = response.find("\"data\"");
    const std::size_t colon = data == std::string::npos
        ? std::string::npos : response.find(':', data);
    const std::size_t quote = colon == std::string::npos
        ? std::string::npos : response.find('"', colon + 1);
    if (quote == std::string::npos) return false;

    std::string decoded;
    for (std::size_t index = quote + 1; index < response.size(); ++index) {
        const char current = response[index];
        if (current == '"') {
            value = std::move(decoded);
            return true;
        }
        if (current != '\\') {
            decoded.push_back(current);
            continue;
        }
        if (++index >= response.size()) return false;
        switch (response[index]) {
            case '"': decoded.push_back('"'); break;
            case '\\': decoded.push_back('\\'); break;
            case '/': decoded.push_back('/'); break;
            case 'b': decoded.push_back('\b'); break;
            case 'f': decoded.push_back('\f'); break;
            case 'n': decoded.push_back('\n'); break;
            case 'r': decoded.push_back('\r'); break;
            case 't': decoded.push_back('\t'); break;
            case 'u': {
                if (index + 4 >= response.size()) return false;
                unsigned int codepoint = 0;
                for (int digit = 0; digit < 4; ++digit) {
                    const char hex = response[++index];
                    codepoint <<= 4;
                    if (hex >= '0' && hex <= '9') codepoint |= hex - '0';
                    else if (hex >= 'a' && hex <= 'f') codepoint |= hex - 'a' + 10;
                    else if (hex >= 'A' && hex <= 'F') codepoint |= hex - 'A' + 10;
                    else return false;
                }
                if (codepoint >= 0xD800 && codepoint <= 0xDBFF) {
                    if (index + 6 >= response.size() ||
                        response[index + 1] != '\\' ||
                        response[index + 2] != 'u')
                        return false;
                    index += 2;
                    unsigned int low = 0;
                    for (int digit = 0; digit < 4; ++digit) {
                        const char hex = response[++index];
                        low <<= 4;
                        if (hex >= '0' && hex <= '9') low |= hex - '0';
                        else if (hex >= 'a' && hex <= 'f') low |= hex - 'a' + 10;
                        else if (hex >= 'A' && hex <= 'F') low |= hex - 'A' + 10;
                        else return false;
                    }
                    if (low < 0xDC00 || low > 0xDFFF) return false;
                    codepoint = 0x10000 + ((codepoint - 0xD800) << 10) +
                        (low - 0xDC00);
                } else if (codepoint >= 0xDC00 && codepoint <= 0xDFFF) {
                    return false;
                }
                appendUtf8(decoded, codepoint);
                break;
            }
            default: return false;
        }
    }
    return false;
}
}

bool launchMusic(const MusicTrack& track, double startPositionSeconds) {
    if (track.path.empty() || access(track.path.c_str(), R_OK) != 0) {
        std::fprintf(stderr, "KiddOS: music file missing or unreadable: %s\n",
                     track.path.c_str());
        return false;
    }

    const std::string ipcPath = "/tmp/kiddos-music-" +
        std::to_string(getpid()) + ".sock";
    (void)unlink(ipcPath.c_str());
    if (!std::isfinite(startPositionSeconds) || startPositionSeconds < 0.0)
        startPositionSeconds = 0.0;
    char startArgument[64];
    std::snprintf(startArgument, sizeof(startArgument), "--start=%.3f",
                  startPositionSeconds);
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
              "--af=lavfi=[loudnorm=I=-16:TP=-2.0:LRA=11]",
              ("--input-ipc-server=" + ipcPath).c_str(),
              startArgument,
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
    lastMusicExitWasNatural = false;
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
    if (!sendMusicCommand("{\"command\":[\"quit\"]}"))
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
    const std::string command =
        "{\"command\":[\"set_property\",\"pause\",true],\"request_id\":" +
        std::to_string(nextRequestId++) + "}";
    std::string response;
    if (sendMusicCommand(command, &response) &&
        response.find("success") != std::string::npos) {
        paused = true;
        return true;
    }
    if (kill(musicPid, SIGSTOP) != 0) return false;
    paused = true;
    return true;
}

bool resumeMusic() {
    if (musicPid <= 0) return false;
    if (!paused) return true;
    const std::string command =
        "{\"command\":[\"set_property\",\"pause\",false],\"request_id\":" +
        std::to_string(nextRequestId++) + "}";
    std::string response;
    if (sendMusicCommand(command, &response) &&
        response.find("success") != std::string::npos) {
        paused = false;
        return true;
    }
    if (kill(musicPid, SIGCONT) != 0) return false;
    paused = false;
    return true;
}

bool seekMusic(double positionSeconds) {
    if (musicPid <= 0 || !std::isfinite(positionSeconds) ||
        positionSeconds < 0.0)
        return false;
    char value[64];
    std::snprintf(value, sizeof(value), "%.3f", positionSeconds);
    const std::string command =
        std::string("{\"command\":[\"set_property\",\"time-pos\",") +
        value + "],\"request_id\":" + std::to_string(nextRequestId++) + "}";
    std::string response;
    return sendMusicCommand(command, &response) &&
        response.find("success") != std::string::npos;
}

bool queryMusicPlaybackState(MusicPlaybackState& state, bool positionOnly) {
    if (musicPid <= 0 || paused) return false;
    MusicPlaybackState next;
    next.hasPosition = requestProperty("playback-time", next.positionSeconds);
    if (positionOnly) {
        // Checkpoints require only the latest position. Keep the cached
        // duration/metadata and fall back to the previous position on failure.
        if (!next.hasPosition) return false;
        state.positionSeconds = next.positionSeconds;
        state.hasPosition = true;
        return true;
    }
    next.hasDuration = requestProperty("duration", next.durationSeconds);
    if (!requestStringProperty("metadata/by-key/title", next.trackTitle) ||
        next.trackTitle.empty())
        (void)requestStringProperty("metadata/by-key/TITLE", next.trackTitle);
    if (!requestStringProperty("metadata/by-key/artist", next.artist) ||
        next.artist.empty())
        (void)requestStringProperty("metadata/by-key/ARTIST", next.artist);
    if (!requestStringProperty("metadata/by-key/album", next.album) ||
        next.album.empty())
        (void)requestStringProperty("metadata/by-key/ALBUM", next.album);
    if (!next.hasPosition && !next.hasDuration) return false;
    state = next;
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

    if (result == musicPid) {
        lastMusicExitWasNatural = WIFEXITED(status) &&
            WEXITSTATUS(status) == 0;
        musicPid = -1;
        paused = false;
        if (!musicIpcPath.empty()) (void)unlink(musicIpcPath.c_str());
        musicIpcPath.clear();
        return false;
    }

    if (result < 0 && errno == ECHILD) {
        lastMusicExitWasNatural = false;
        musicPid = -1;
        paused = false;
        if (!musicIpcPath.empty()) (void)unlink(musicIpcPath.c_str());
        musicIpcPath.clear();
        return false;
    }

    return true;
}

bool musicEndedNaturally() {
    return musicPid <= 0 && lastMusicExitWasNatural;
}
}
