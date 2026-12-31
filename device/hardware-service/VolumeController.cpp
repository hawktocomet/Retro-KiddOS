// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "VolumeController.hpp"

#include "../shared/AudioOutputPolicy.hpp"
#include "../shared/AudioSettingsStore.hpp"

#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#include <sys/wait.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>

namespace {
constexpr const char* kGpioRoot = "/sys/class/gpio";
constexpr const char* kMixer = "/usr/bin/amixer";
constexpr const char* kAplay = "/usr/bin/aplay";
constexpr const char* kGuardControl = "name=KiddOS Output Guard";
constexpr const char* kPcmGuard = "kiddos_guard";
constexpr const char* kSettings = "/storage/.config/kiddos/audio.conf";
constexpr int kPlaybackPathOff = 0;
constexpr int kPlaybackPathSpeakerAndHeadphone = 3;
constexpr int kMixerVolumeMinimum = KiddosAudio::kMixerVolumeMin;

bool writeText(const std::string& path, const char* value) {
    std::ofstream output(path);
    if (!output) return false;
    output << value;
    return output.good();
}

bool runMixer(const char* control, const char* value) {
    const pid_t child = fork();
    if (child < 0) return false;
    if (child == 0) {
        const int nullfd = open("/dev/null", O_WRONLY);
        if (nullfd >= 0) {
            dup2(nullfd, STDOUT_FILENO);
            dup2(nullfd, STDERR_FILENO);
            close(nullfd);
        }
        execl(kMixer, "amixer", "-c", "0", "cset", control, value,
              static_cast<char*>(nullptr));
        _exit(127);
    }
    int status = 0;
    while (waitpid(child, &status, 0) < 0) {
        if (errno != EINTR) return false;
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

bool parseSwitch(const char* value, bool& enabled) {
    if (std::strcmp(value, "on") == 0 || std::strcmp(value, "1") == 0) {
        enabled = true;
        return true;
    }
    if (std::strcmp(value, "off") == 0 || std::strcmp(value, "0") == 0) {
        enabled = false;
        return true;
    }
    return false;
}
}

namespace kiddos {

VolumeController::~VolumeController() {
    if (apply_ && guard_ready_) {
        (void)writeGuardMuted(true);
        (void)writePlaybackPath(false);
        (void)writeMixer(kMixerVolumeMinimum);
    }
    if (up_fd_ >= 0) close(up_fd_);
    if (down_fd_ >= 0) close(down_fd_);
}

bool VolumeController::openGpio(int number, int& fd) {
    const std::string directory =
        std::string(kGpioRoot) + "/gpio" + std::to_string(number);
    if (access(directory.c_str(), F_OK) != 0) {
        const int exportFd = open((std::string(kGpioRoot) + "/export").c_str(),
                                  O_WRONLY | O_CLOEXEC);
        if (exportFd < 0) return false;
        const std::string numberText = std::to_string(number);
        const ssize_t count = write(exportFd, numberText.c_str(), numberText.size());
        close(exportFd);
        if (count != static_cast<ssize_t>(numberText.size()) &&
            access(directory.c_str(), F_OK) != 0)
            return false;
        for (int attempt = 0; attempt < 100 && access(directory.c_str(), F_OK) != 0;
             ++attempt)
            usleep(10000);
    }

    const std::string base = directory + "/";
    if (!writeText(base + "direction", "in") ||
        !writeText(base + "active_low", "0"))
        return false;
    fd = open((base + "value").c_str(), O_RDONLY | O_CLOEXEC);
    return fd >= 0;
}

bool VolumeController::readGpio(int fd, int& value) {
    char buffer[8]{};
    if (lseek(fd, 0, SEEK_SET) < 0) return false;
    const ssize_t count = read(fd, buffer, sizeof(buffer) - 1);
    if (count <= 0) return false;
    char* end = nullptr;
    const long parsed = std::strtol(buffer, &end, 10);
    if (end == buffer || (parsed != 0 && parsed != 1)) return false;
    value = static_cast<int>(parsed);
    return true;
}

bool VolumeController::readMixer(int& left, int& right) {
    FILE* pipe = popen("/usr/bin/amixer -c 0 cget numid=3 2>/dev/null", "r");
    if (!pipe) return false;
    char line[256];
    bool found = false;
    while (std::fgets(line, sizeof(line), pipe)) {
        if (std::sscanf(line, " : values=%d,%d", &left, &right) == 2) {
            found = true;
            break;
        }
    }
    const int status = pclose(pipe);
    return found && status == 0;
}

bool VolumeController::readMixerControl(const char* control, int& value) {
    char command[256];
    const int count = std::snprintf(command, sizeof(command),
        "/usr/bin/amixer -c 0 cget '%s' 2>/dev/null", control);
    if (count <= 0 || static_cast<std::size_t>(count) >= sizeof(command))
        return false;
    FILE* pipe = popen(command, "r");
    if (!pipe) return false;
    char line[256];
    bool found = false;
    while (std::fgets(line, sizeof(line), pipe)) {
        if (std::sscanf(line, " : values=%d", &value) == 1) {
            found = true;
            break;
        }
    }
    const int status = pclose(pipe);
    return found && status == 0;
}

bool VolumeController::readGuardMuted(bool& muted) {
    char command[256];
    const int count = std::snprintf(command, sizeof(command),
        "/usr/bin/amixer -c 0 cget '%s' 2>/dev/null", kGuardControl);
    if (count <= 0 || static_cast<std::size_t>(count) >= sizeof(command))
        return false;
    FILE* pipe = popen(command, "r");
    if (!pipe) return false;
    char line[256];
    bool found = false;
    while (std::fgets(line, sizeof(line), pipe)) {
        char left[16]{};
        char right[16]{};
        if (std::sscanf(line, " : values=%15[^,],%15s", left, right) == 2) {
            bool leftEnabled = false;
            bool rightEnabled = false;
            if (parseSwitch(left, leftEnabled) &&
                parseSwitch(right, rightEnabled) &&
                leftEnabled == rightEnabled) {
                muted = !leftEnabled;
                found = true;
            }
            break;
        }
    }
    const int status = pclose(pipe);
    return found && status == 0;
}

bool VolumeController::writeMixer(int value) {
    char argument[32];
    std::snprintf(argument, sizeof(argument), "%d,%d", value, value);
    return runMixer("numid=3", argument);
}

bool VolumeController::writePlaybackPath(bool enabled) {
    if (!runMixer("numid=1", enabled ? "3" : "0")) return false;
    int actual = -1;
    return readMixerControl("numid=1", actual) &&
           actual == (enabled ? kPlaybackPathSpeakerAndHeadphone
                              : kPlaybackPathOff);
}

bool VolumeController::writeGuardMuted(bool muted) {
    if (!runMixer(kGuardControl, muted ? "0,0" : "1,1")) return false;
    bool actualMuted = !muted;
    return readGuardMuted(actualMuted) && actualMuted == muted;
}

bool VolumeController::openGuardPcm() {
    const pid_t child = fork();
    if (child < 0) return false;
    if (child == 0) {
        const int nullfd = open("/dev/null", O_WRONLY);
        if (nullfd >= 0) {
            dup2(nullfd, STDOUT_FILENO);
            dup2(nullfd, STDERR_FILENO);
            close(nullfd);
        }
        // /dev/null is empty: this opens the PCM only to create the ALSA
        // software guard control and submits no audio frames.
        execl(kAplay, "aplay", "-q", "-D", kPcmGuard, "-t", "raw",
              "-f", "S16_LE", "-c", "2", "-r", "48000", "/dev/null",
              static_cast<char*>(nullptr));
        _exit(127);
    }
    int status = 0;
    while (waitpid(child, &status, 0) < 0) {
        if (errno != EINTR) return false;
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

bool VolumeController::applyPolicy(bool forceGuardedTransition) {
    if (!guard_ready_) return false;
    KiddosAudio::normalize(settings_);
    auto execute = [&](const KiddosAudio::OutputStep& step) {
        switch (step.operation) {
            case KiddosAudio::OutputOperation::MuteGuard:
                return writeGuardMuted(true);
            case KiddosAudio::OutputOperation::SetMixer: {
                if (!writeMixer(step.value)) return false;
                int left = -1;
                int right = -1;
                return readMixer(left, right) &&
                       left == step.value && right == step.value &&
                       left <= KiddosAudio::kMixerVolumeMax &&
                       right <= KiddosAudio::kMixerVolumeMax;
            }
            case KiddosAudio::OutputOperation::EnablePath:
                if (!writePlaybackPath(true)) return false;
                path_enabled_ = true;
                return true;
            case KiddosAudio::OutputOperation::DisablePath:
                if (!writePlaybackPath(false)) return false;
                path_enabled_ = false;
                return true;
            case KiddosAudio::OutputOperation::VerifyMixer: {
                int left = -1;
                int right = -1;
                return readMixer(left, right) &&
                       left == step.value && right == step.value &&
                       left <= KiddosAudio::kMixerVolumeMax &&
                       right <= KiddosAudio::kMixerVolumeMax;
            }
            case KiddosAudio::OutputOperation::UnmuteGuard:
                return writeGuardMuted(false);
        }
        return false;
    };
    auto failSafe = [&]() {
        // Keep the PCM gate closed while attempting hardware mute. Even if an
        // ALSA operation fails, the path is then forced off best-effort.
        (void)writeGuardMuted(true);
        (void)writePlaybackPath(false);
        path_enabled_ = false;
        (void)writeMixer(kMixerVolumeMinimum);
    };
    // Route devices can restore a stale mixer value while a client opens the
    // guarded PCM. A gameplay launch therefore takes the same muted, verified
    // transition as startup, even when our cached route flag says enabled.
    return KiddosAudio::applyOutputPlan(settings_,
                                        path_enabled_ &&
                                            !forceGuardedTransition,
                                        execute,
                                        failSafe);
}

bool VolumeController::persist() {
    KiddosAudio::Settings updated;
    KiddosAudio::SettingsStore store(kSettings);
    if (!store.saveRuntimeState(settings_.volume, settings_.muted, updated)) {
        std::fprintf(stderr, "Volume: failed to persist audio state\n");
        return false;
    }
    settings_ = updated;
    return true;
}

bool VolumeController::initialize(bool apply) {
    apply_ = apply;
    if (!openGpio(123, up_fd_) || !openGpio(116, down_fd_)) {
        std::fprintf(stderr, "Volume: direction GPIO setup failed\n");
        return false;
    }

    KiddosAudio::SettingsStore store(kSettings);
    if (!store.ensure(settings_)) {
        std::fprintf(stderr,
            "Volume: audio settings are missing, unreadable, or malformed; "
            "refusing to overwrite them\n");
        return false;
    }

    if (apply_) {
        if (!openGuardPcm()) {
            std::fprintf(stderr,
                "Volume: cannot initialize the shared ALSA output guard\n");
            return false;
        }
        guard_ready_ = writeGuardMuted(true);
        if (!guard_ready_) {
            std::fprintf(stderr,
                "Volume: cannot engage the shared ALSA output guard\n");
            return false;
        }
    }

    int left = 0;
    int right = 0;
    if (!readMixer(left, right)) {
        std::fprintf(stderr, "Volume: cannot read current mixer volume\n");
        return false;
    }

    if (!readGpio(up_fd_, last_up_) || !readGpio(down_fd_, last_down_)) {
        std::fprintf(stderr, "Volume: cannot read initial GPIO state\n");
        return false;
    }
    candidate_up_ = last_up_;
    candidate_down_ = last_down_;
    up_samples_ = down_samples_ = 4;

    if (apply_ && !applyPolicy()) {
        std::fprintf(stderr, "Volume: failed to apply startup volume policy\n");
        return false;
    }
    std::printf("Volume policy: stored=%d/%d muted=%d, mixer=%d,%d, mode=%s\n",
                settings_.volume, settings_.maximum, settings_.muted,
                left, right, apply_ ? "APPLY" : "OBSERVE ONLY");
    return true;
}

bool VolumeController::reloadSettings() {
    KiddosAudio::Settings loaded;
    KiddosAudio::SettingsStore store(kSettings);
    if (!store.load(loaded)) return false;
    settings_ = loaded;
    if (apply_ && !applyPolicy()) return false;
    return true;
}

bool VolumeController::prepareForPlayback() {
    if (!apply_ || !guard_ready_) return false;
    KiddosAudio::Settings loaded;
    KiddosAudio::SettingsStore store(kSettings);
    if (!store.load(loaded)) return false;
    settings_ = loaded;
    return applyPolicy(true);
}

bool VolumeController::toggleMute() {
    const KiddosAudio::Settings before = settings_;
    if (!KiddosAudio::toggleMute(settings_)) return false;
    if (!persist()) {
        settings_ = before;
        return false;
    }
    if (apply_ && !applyPolicy()) {
        settings_ = before;
        (void)persist();
        return false;
    }
    return true;
}

bool VolumeController::adjust(int direction) {
    const KiddosAudio::Settings before = settings_;
    if (!KiddosAudio::adjust(settings_, direction)) return false;
    if (!persist()) {
        settings_ = before;
        return false;
    }
    if (apply_ && !applyPolicy()) {
        std::fprintf(stderr, "Volume: failed to apply mixer/path policy\n");
        settings_ = before;
        (void)persist();
        return false;
    }
    std::printf("Volume policy: %d/%d muted=%d\n", settings_.volume,
                settings_.maximum, settings_.muted);
    std::fflush(stdout);
    return true;
}

bool VolumeController::poll() {
    bool activity = false;
    auto update = [](int sample, int& candidate, int& samples, int& stable) {
        if (sample != candidate) {
            candidate = sample;
            samples = 1;
            return false;
        }
        if (samples < 4) ++samples;
        if (samples == 4 && stable != candidate) {
            stable = candidate;
            return true;
        }
        return false;
    };

    int up = last_up_;
    int down = last_down_;
    if (readGpio(up_fd_, up) &&
        update(up, candidate_up_, up_samples_, last_up_) && last_up_ == 0) {
        activity = adjust(1);
    }
    if (readGpio(down_fd_, down) &&
        update(down, candidate_down_, down_samples_, last_down_) &&
        last_down_ == 0) {
        activity = adjust(-1) || activity;
    }
    return activity;
}

}  // namespace kiddos
