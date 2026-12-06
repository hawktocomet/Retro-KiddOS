// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include <linux/joystick.h>
#include <linux/input.h>

#include "BrightnessPolicy.hpp"
#include "BrightnessSettingsStore.hpp"
#include "BrightnessLimitStore.hpp"
#include "MusicScreenTimeoutPolicy.hpp"
#include "../shared/HomeGesturePolicy.hpp"
#include "../shared/HardwareControlProtocol.hpp"
#include "../shared/MusicPocketPolicy.hpp"
#include "VolumeController.hpp"

#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
#include <signal.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <string>
#include <sys/ioctl.h>
#include <sys/wait.h>

namespace {
volatile sig_atomic_t running = 1;

constexpr const char* kJoystick = "/dev/input/js0";
constexpr const char* kGamepadName = "GO-Super Gamepad";
constexpr const char* kSocket = "/tmp/kiddos-hardware.sock";
constexpr const char* kBrightness =
    "/sys/class/backlight/backlight/brightness";
constexpr const char* kBacklightPower =
    "/sys/class/backlight/backlight/bl_power";
constexpr const char* kMaxBrightness =
    "/sys/class/backlight/backlight/max_brightness";
constexpr const char* kBrightnessSettings =
    "/storage/.config/kiddos/brightness.conf";
constexpr const char* kPowerKeyName = "rk8xx_pwrkey";

using Clock = kiddos::MusicScreenTimeoutPolicy::Clock;
using Action = kiddos::MusicScreenTimeoutPolicy::Action;

void stop(int) { running = 0; }

bool readInteger(const char* path, int& result) {
    std::ifstream input(path);
    return static_cast<bool>(input >> result);
}

bool writeInteger(const char* path, int value) {
    std::ofstream output(path);
    if (!output) return false;
    output << value << '\n';
    return output.good();
}

int openJoystickOnce() {
    const int fd = open(kJoystick, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd >= 0)
        std::printf("Opened %s\n", kJoystick);
    return fd;
}

int openGamepadEvents() {
    DIR* directory = opendir("/dev/input");
    if (!directory) return -1;
    int result = -1;
    while (dirent* entry = readdir(directory)) {
        if (std::strncmp(entry->d_name, "event", 5) != 0) continue;
        const std::string path = std::string("/dev/input/") + entry->d_name;
        const int fd = open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;
        char name[256]{};
        if (ioctl(fd, EVIOCGNAME(sizeof(name)), name) >= 0 &&
            std::strcmp(name, kGamepadName) == 0) {
            result = fd;
            std::printf("Opened hardware event stream %s\n", path.c_str());
            break;
        }
        close(fd);
    }
    closedir(directory);
    return result;
}

int openPowerKeyEvents() {
    DIR* directory = opendir("/dev/input");
    if (!directory) return -1;
    int result = -1;
    while (dirent* entry = readdir(directory)) {
        if (std::strncmp(entry->d_name, "event", 5) != 0) continue;
        const std::string path = std::string("/dev/input/") + entry->d_name;
        const int fd = open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;
        char name[256]{};
        if (ioctl(fd, EVIOCGNAME(sizeof(name)), name) >= 0 &&
            std::strcmp(name, kPowerKeyName) == 0) {
            if (ioctl(fd, EVIOCGRAB, 1) == 0) {
                result = fd;
                std::printf("Claimed music-session power key %s\n",
                            path.c_str());
                break;
            }
            std::fprintf(stderr, "Cannot claim %s: %s\n", path.c_str(),
                         std::strerror(errno));
        }
        close(fd);
    }
    closedir(directory);
    return result;
}

void releasePowerKeyEvents(int& fd) {
    if (fd < 0) return;
    (void)ioctl(fd, EVIOCGRAB, 0);
    close(fd);
    fd = -1;
}

pid_t requestConfiguredPowerAction() {
    const pid_t child = fork();
    if (child < 0) {
        std::fprintf(stderr, "Cannot dispatch configured power action: %s\n",
                     std::strerror(errno));
        return -1;
    }
    if (child == 0) {
        execlp("systemctl", "systemctl", "suspend", nullptr);
        _exit(127);
    }
    return child;
}

int openControlSocket() {
    const int fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        std::fprintf(stderr, "Cannot create hardware control socket: %s\n",
                     std::strerror(errno));
        return -1;
    }

    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    std::snprintf(address.sun_path, sizeof(address.sun_path), "%s", kSocket);

    // Remove a stale socket left behind by an unclean previous shutdown.
    unlink(kSocket);

    if (bind(fd, reinterpret_cast<sockaddr*>(&address),
             sizeof(address)) < 0) {
        std::fprintf(stderr, "Cannot bind %s: %s\n",
                     kSocket, std::strerror(errno));
        close(fd);
        return -1;
    }

    if (chmod(kSocket, 0666) < 0) {
        std::fprintf(stderr, "Cannot set socket permissions: %s\n",
                     std::strerror(errno));
        close(fd);
        unlink(kSocket);
        return -1;
    }

    std::printf("Listening on %s\n", kSocket);
    return fd;
}
}

int main(int argc, char** argv) {
    bool apply = false;
    if (argc == 2 && std::strcmp(argv[1], "--apply") == 0) {
        apply = true;
    } else if (argc != 1) {
        std::fprintf(stderr, "Usage: %s [--apply]\n", argv[0]);
        return 2;
    }

    signal(SIGINT, stop);
    signal(SIGTERM, stop);

    if (apply && setenv("ALSA_CONFIG_PATH",
            "/storage/.config/kiddos/alsa-output.conf", 1) != 0) {
        std::fprintf(stderr, "Cannot select KiddOS ALSA output policy\n");
        return 1;
    }

    int hardwareBrightness = 50;
    int hardwareMaximum = 99;

    if (!readInteger(kBrightness, hardwareBrightness)) {
        std::fprintf(stderr,
                     "Cannot read current brightness; using 50 as baseline\n");
    }
    if (!readInteger(kMaxBrightness, hardwareMaximum) || hardwareMaximum < 1)
        hardwareMaximum = 99;

    kiddos::BrightnessSettingsStore brightnessStore(kBrightnessSettings);
    int brightnessPercent = 50;
    bool brightnessMigrated = false;
    if (!brightnessStore.loadOrInitialize(
            hardwareBrightness, hardwareMaximum, apply, brightnessPercent,
            brightnessMigrated)) {
        std::fprintf(stderr,
                     "Cannot load or persist normal brightness settings\n");
        if (apply)
            return 1;
        brightnessPercent = kiddos::hardwareBrightnessToPercent(
            hardwareBrightness, hardwareMaximum);
    }
    if (brightnessMigrated)
        std::printf("Normalized legacy brightness to %d%%\n",
                    brightnessPercent);

    kiddos::BrightnessLimitStore brightnessLimitStore;
    int brightnessMaximumPercent = 100;
    if (!brightnessLimitStore.loadOrDefault(brightnessMaximumPercent)) {
        std::fprintf(stderr,
            "Cannot load brightness maximum; refusing to replace settings\n");
        if (apply) return 1;
        brightnessMaximumPercent = 100;
    }
    const int unclampedBrightness = brightnessPercent;
    brightnessPercent = kiddos::clampBrightnessToMaximum(
        brightnessPercent, brightnessMaximumPercent);
    if (apply && brightnessPercent != unclampedBrightness &&
        !brightnessStore.save(brightnessPercent)) {
        std::fprintf(stderr,
            "Cannot persist brightness clamped to the configured maximum\n");
        return 1;
    }

    if (apply) {
        const int restoredBrightness = kiddos::brightnessPercentToHardware(
            brightnessPercent, hardwareMaximum);
        if (!writeInteger(kBrightness, restoredBrightness)) {
            std::fprintf(stderr,
                         "Cannot restore brightness at service startup: %s\n",
                         std::strerror(errno));
            return 1;
        }
        if (!writeInteger(kBacklightPower, 0)) {
            std::fprintf(stderr,
                         "Cannot unblank display at service startup: %s\n",
                         std::strerror(errno));
            return 1;
        }
    }

    std::printf("KiddOS hardware service: mode=%s, brightness=%d/%d\n",
                apply ? "APPLY" : "OBSERVE ONLY", brightnessPercent,
                brightnessMaximumPercent);

    kiddos::VolumeController volume;
    const bool volume_ready = volume.initialize(apply);
    if (!volume_ready) {
        std::fprintf(stderr,
                     "Volume controller unavailable; GPIO activity disabled\n");
        if (apply) {
            // Never launch the child-facing UI if we cannot establish the
            // global output guard and enforce the configured maximum.
            return 1;
        }
    }

    const int socketFd = openControlSocket();
    if (socketFd < 0)
        return 1;

    kiddos::MusicScreenTimeoutPolicy timeout;
    KiddosControl::HomeGesturePolicy homeGesture;
    KiddosControl::MuteDebouncePolicy muteDebounce;
    int joystickFd = -1;
    auto nextJoystickAttempt = Clock::now();
    int gamepadFd = -1;
    auto nextGamepadAttempt = Clock::now();
    int powerKeyFd = -1;
    auto nextPowerKeyAttempt = Clock::now();
    auto nextRestoreAttempt = Clock::now();
    KiddosControl::MusicPocketPolicy pocketPolicy;
    pid_t powerActionPid = -1;
    bool powerKeyUnavailableLogged = false;
    bool restorePending = false;

    auto sendAudioState = [&]() {
        const auto& state = volume.settings();
        (void)KiddosControl::sendAudio(
            state.muted ? 0 : state.volume, state.maximum, state.muted);
    };
    if (volume_ready) sendAudioState();
    (void)KiddosControl::sendUiMessage("POCKET 0");

    auto writeHardwareBacklight = [&](int value, const char* reason) {
        if (!apply) {
            std::printf("Backlight %d (%s; not written)\n", value, reason);
            return true;
        }
        if (!writeInteger(kBrightness, value)) {
            std::fprintf(stderr, "Backlight write failed: %s\n",
                         std::strerror(errno));
            return false;
        }
        std::printf("Backlight=%d (%s)\n", value, reason);
        std::fflush(stdout);
        return true;
    };
    auto writeBacklight = [&](int percent, const char* reason) {
        percent = std::min(percent, brightnessMaximumPercent);
        const int value = kiddos::brightnessPercentToHardware(
            percent, hardwareMaximum);
        if (!apply) {
            std::printf("Backlight logical=%d%% maps to %d (%s; not written)\n",
                        percent, value, reason);
            return true;
        }
        if (!writeInteger(kBrightness, value)) {
            std::fprintf(stderr, "Backlight write failed: %s\n",
                         std::strerror(errno));
            return false;
        }
        std::printf("Backlight=%d logical=%d%% (%s)\n", value, percent,
                    reason);
        std::fflush(stdout);
        return true;
    };

    auto setBacklightPower = [&](int value, const char* reason) {
        if (!apply) {
            std::printf("Backlight power=%d (%s; not written)\n", value,
                        reason);
            return true;
        }
        if (!writeInteger(kBacklightPower, value)) {
            std::fprintf(stderr, "Backlight power write failed: %s\n",
                         std::strerror(errno));
            return false;
        }
        std::printf("Backlight power=%d (%s)\n", value, reason);
        std::fflush(stdout);
        return true;
    };

    auto applyAction = [&](Action action) {
        if (action == Action::TurnScreenOff) {
            writeHardwareBacklight(1, "music inactivity timeout");
        } else if (action == Action::TurnScreenOn) {
            writeBacklight(brightnessPercent, "music screen wake/restore");
        }
    };

    auto enterPocket = [&]() {
        if (!pocketPolicy.active() || pocketPolicy.pocketed())
            return false;
        if (!KiddosControl::sendUiMessage("POCKET 1")) {
            std::fprintf(stderr,
                         "Cannot notify UI before entering Pocket Mode\n");
            return false;
        }
        if (!setBacklightPower(4, "music Pocket Mode")) {
            (void)KiddosControl::sendUiMessage("POCKET 0");
            return false;
        }
        if (!writeBacklight(brightnessPercent,
                            "store current limited brightness for Pocket Mode")) {
            if (setBacklightPower(0, "recover failed Pocket Mode entry")) {
                (void)KiddosControl::sendUiMessage("POCKET 0");
            } else {
                pocketPolicy.setPocketed(true);
                restorePending = true;
                nextRestoreAttempt = Clock::now() +
                                     std::chrono::seconds(1);
                (void)KiddosControl::sendUiMessage("POCKET 1");
            }
            return false;
        }
        (void)timeout.physicalActivity(Clock::now());
        pocketPolicy.setPocketed(true);
        restorePending = false;
        std::puts("Music Pocket Mode enabled");
        return true;
    };

    auto restorePocketDisplay = [&](const char* reason) {
        (void)timeout.physicalActivity(Clock::now());
        if (!writeBacklight(brightnessPercent, reason))
            return false;
        if (!setBacklightPower(0, reason))
            return false;
        pocketPolicy.setPocketed(false);
        restorePending = false;
        (void)KiddosControl::sendUiMessage("POCKET 0");
        std::puts("Music Pocket Mode disabled; display restored");
        return true;
    };

    auto releasePowerKeySession = [&](const char* reason) {
        const bool wasPocketed = pocketPolicy.pocketed();
        (void)pocketPolicy.endMusicSession();
        if (wasPocketed) {
            restorePending = true;
            if (!restorePocketDisplay(reason))
                nextRestoreAttempt = Clock::now() + std::chrono::seconds(1);
        }
        releasePowerKeyEvents(powerKeyFd);
    };

    auto endMusicPocketSession = [&]() {
        const bool wasPocketed = pocketPolicy.pocketed();
        const Action inactivityAction = timeout.musicInactive();
        if (!wasPocketed)
            applyAction(inactivityAction);
        releasePowerKeySession("restore display after music session");
        if (powerActionPid > 0) {
            int status = 0;
            if (waitpid(powerActionPid, &status, WNOHANG) == powerActionPid)
                powerActionPid = -1;
        }
    };

    auto physicalActivity = [&](int brightnessButton) {
        if (pocketPolicy.pocketed())
            return;
        const auto now = Clock::now();
        bool brightnessChanged = false;

        // Adjust saved brightness before waking so brightness buttons work
        // while the screen is off as well as while it is on.
        if (brightnessButton == 16 || brightnessButton == 17) {
            const int next = kiddos::adjustBrightness(
                brightnessPercent,
                static_cast<unsigned int>(brightnessButton));
            const int limited = kiddos::clampBrightnessToMaximum(
                next, brightnessMaximumPercent);
            if (limited != brightnessPercent &&
                (!apply || brightnessStore.save(limited))) {
                brightnessPercent = limited;
                brightnessChanged = true;
                std::printf("Brightness setting: %d%%\n", brightnessPercent);
                char message[48];
                std::snprintf(message, sizeof(message), "BRIGHTNESS %d",
                              brightnessPercent);
                (void)KiddosControl::sendUiMessage(message);
            } else if (limited != brightnessPercent) {
                std::fprintf(stderr,
                    "Could not persist brightness selection; keeping %d%%\n",
                    brightnessPercent);
            }
        }

        const Action action = timeout.physicalActivity(now);
        if (action != Action::None) {
            applyAction(action);
        } else if (brightnessChanged && !timeout.screenOff()) {
            writeBacklight(brightnessPercent, "brightness button");
        }
    };

    while (running) {
        const auto now = Clock::now();

        if (timeout.active() &&
            access(KiddosControl::kUiSocketPath, F_OK) != 0) {
            std::fprintf(stderr,
                         "UI control socket disappeared; ending music power session\n");
            endMusicPocketSession();
        }

        if (timeout.active() && !pocketPolicy.active() &&
            !pocketPolicy.pocketed() && !restorePending &&
            powerKeyFd < 0 && now >= nextPowerKeyAttempt) {
            powerKeyFd = openPowerKeyEvents();
            nextPowerKeyAttempt = now + std::chrono::seconds(1);
            if (powerKeyFd >= 0) {
                pocketPolicy.beginMusicSession();
                powerKeyUnavailableLogged = false;
                std::puts("Music-session power-key handling enabled");
                (void)KiddosControl::sendUiMessage("POCKET 0");
            } else if (!powerKeyUnavailableLogged) {
                std::fprintf(stderr,
                    "Music Pocket Mode unavailable: cannot claim %s input\n",
                    kPowerKeyName);
                powerKeyUnavailableLogged = true;
            }
        }

        if (!timeout.active() && pocketPolicy.active())
            endMusicPocketSession();

        if (restorePending && pocketPolicy.pocketed() && now >= nextRestoreAttempt) {
            if (!restorePocketDisplay("retry display restoration"))
                nextRestoreAttempt = now + std::chrono::seconds(1);
        }

        if (powerActionPid > 0) {
            int status = 0;
            const pid_t completed = waitpid(powerActionPid, &status, WNOHANG);
            if (completed == powerActionPid) {
                if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
                    std::fprintf(stderr,
                        "Configured power action returned unsuccessfully\n");
                powerActionPid = -1;
            }
        }

        if (joystickFd < 0 && now >= nextJoystickAttempt) {
            joystickFd = openJoystickOnce();
            nextJoystickAttempt = now + std::chrono::seconds(1);
        }

        if (volume_ready && volume.poll()) {
            physicalActivity(-1);
            sendAudioState();
        }

        if (gamepadFd < 0 && now >= nextGamepadAttempt) {
            gamepadFd = openGamepadEvents();
            nextGamepadAttempt = now + std::chrono::seconds(1);
        }

        pollfd descriptors[4]{};
        descriptors[0] = {socketFd, POLLIN, 0};
        nfds_t descriptorCount = 1;
        int joystickIndex = -1;
        int gamepadIndex = -1;
        int powerKeyIndex = -1;

        if (joystickFd >= 0) {
            joystickIndex = static_cast<int>(descriptorCount);
            descriptors[descriptorCount++] = {joystickFd, POLLIN, 0};
        }
        if (gamepadFd >= 0) {
            gamepadIndex = static_cast<int>(descriptorCount);
            descriptors[descriptorCount++] = {gamepadFd, POLLIN, 0};
        }
        if (powerKeyFd >= 0) {
            powerKeyIndex = static_cast<int>(descriptorCount);
            descriptors[descriptorCount++] = {powerKeyFd, POLLIN, 0};
        }

        const int ready = poll(descriptors, descriptorCount, 10);
        if (ready < 0) {
            if (errno == EINTR)
                continue;
            std::perror("hardware service poll");
            break;
        }

        if (descriptors[0].revents & POLLIN) {
            while (true) {
                char message[64]{};
                const ssize_t count = recv(socketFd, message,
                                           sizeof(message) - 1, 0);
                if (count < 0 && errno == EINTR)
                    continue;
                if (count < 0 &&
                    (errno == EAGAIN || errno == EWOULDBLOCK))
                    break;
                if (count < 0) {
                    std::fprintf(stderr, "Socket receive failed: %s\n",
                                 std::strerror(errno));
                    break;
                }

                message[count] = '\0';
                const auto messageTime = Clock::now();

                if (std::strcmp(message, "MUSIC_ACTIVE") == 0) {
                    if (timeout.active()) {
                        timeout.heartbeat(messageTime);
                    } else {
                        timeout.musicActive(messageTime);
                        std::puts("Music screen timeout enabled");
                    }
                    char pocketMessage[16];
                    std::snprintf(pocketMessage, sizeof(pocketMessage),
                                  "POCKET %d",
                                  pocketPolicy.pocketed() ? 1 : 0);
                    (void)KiddosControl::sendUiMessage(pocketMessage);
                } else if (std::strcmp(message, "MUSIC_INACTIVE") == 0) {
                    endMusicPocketSession();
                    std::puts("Music screen timeout disabled");
                } else if (std::strcmp(message, "RELOAD_AUDIO") == 0) {
                    if (volume_ready && volume.reloadSettings()) {
                        sendAudioState();
                        std::puts("Reloaded parent audio policy");
                    } else {
                        std::fprintf(stderr,
                            "Could not reload parent audio policy\n");
                    }
                } else if (std::strcmp(message, "RELOAD_BRIGHTNESS") == 0) {
                    int maximum = brightnessMaximumPercent;
                    if (!brightnessLimitStore.loadOrDefault(maximum)) {
                        std::fprintf(stderr,
                            "Could not reload brightness maximum\n");
                        continue;
                    }
                    brightnessMaximumPercent = maximum;
                    const int limited = kiddos::clampBrightnessToMaximum(
                        brightnessPercent, brightnessMaximumPercent);
                    if (limited != brightnessPercent) {
                        brightnessPercent = limited;
                        if (!brightnessStore.save(brightnessPercent))
                            std::fprintf(stderr,
                                "Could not persist clamped brightness setting\n");
                        if (!timeout.screenOff())
                            writeBacklight(brightnessPercent,
                                           "lowered parent brightness maximum");
                    }
                    std::printf("Reloaded maximum brightness: %d%%\n",
                                brightnessMaximumPercent);
                }
            }
        }

        if (joystickFd >= 0 && joystickIndex >= 0) {
            const short events = descriptors[joystickIndex].revents;

            if (events & (POLLERR | POLLHUP | POLLNVAL)) {
                std::fprintf(stderr, "Joystick disconnected\n");
                close(joystickFd);
                joystickFd = -1;
                nextJoystickAttempt = Clock::now() +
                                      std::chrono::seconds(1);
            } else if (events & POLLIN) {
                bool reconnect = false;

                while (true) {
                    js_event event{};
                    const ssize_t count =
                        read(joystickFd, &event, sizeof(event));

                    if (count < 0 && errno == EINTR)
                        continue;
                    if (count < 0 &&
                        (errno == EAGAIN || errno == EWOULDBLOCK))
                        break;
                    if (count != static_cast<ssize_t>(sizeof(event))) {
                        std::fprintf(stderr,
                                     "Joystick read failed or short event\n");
                        reconnect = true;
                        break;
                    }

                    if (event.type & JS_EVENT_INIT)
                        continue;

                    if (event.type == JS_EVENT_BUTTON && event.value == 1) {
                        // The event interface owns brightness actions. Keep
                        // joystick activity only for display wake behavior.
                        physicalActivity(-1);
                    } else if (event.type == JS_EVENT_AXIS) {
                        physicalActivity(-1);
                    }
                }

                if (reconnect) {
                    close(joystickFd);
                    joystickFd = -1;
                    nextJoystickAttempt = Clock::now() +
                                          std::chrono::seconds(1);
                }
            }
        }

        if (gamepadFd >= 0 && gamepadIndex >= 0) {
            const short events = descriptors[gamepadIndex].revents;
            if (events & (POLLERR | POLLHUP | POLLNVAL)) {
                close(gamepadFd);
                gamepadFd = -1;
                nextGamepadAttempt = Clock::now() + std::chrono::seconds(1);
            } else if (events & POLLIN) {
                input_event event{};
                while (true) {
                    const ssize_t count = read(gamepadFd, &event, sizeof(event));
                    if (count < 0 && errno == EINTR) continue;
                    if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
                        break;
                    if (count != static_cast<ssize_t>(sizeof(event))) break;
                    if (event.type != EV_KEY) continue;

                    const auto eventTime = Clock::now();
                    const bool suppressBrightness =
                        homeGesture.observe(event.code, event.value, eventTime);
                    if (!suppressBrightness && event.code == 708 &&
                        event.value == 1)
                        physicalActivity(16);
                    else if (!suppressBrightness && event.code == 709 &&
                             event.value == 1)
                        physicalActivity(17);
                    else if (event.code == 313 && event.value == 1 &&
                             muteDebounce.acceptPress(eventTime)) {
                        if (volume_ready && volume.toggleMute()) {
                            physicalActivity(-1);
                            sendAudioState();
                        }
                    }
                }
            }
        }

        if (powerKeyFd >= 0 && powerKeyIndex >= 0) {
            const short events = descriptors[powerKeyIndex].revents;
            if (events & (POLLERR | POLLHUP | POLLNVAL)) {
                std::fprintf(stderr, "Power-key input disconnected\n");
                releasePowerKeySession(
                    "restore display after power-key input loss");
                nextPowerKeyAttempt = Clock::now() +
                                      std::chrono::seconds(1);
            } else if (events & POLLIN) {
                bool disconnected = false;
                while (true) {
                    input_event event{};
                    const ssize_t count =
                        read(powerKeyFd, &event, sizeof(event));
                    if (count < 0 && errno == EINTR)
                        continue;
                    if (count < 0 &&
                        (errno == EAGAIN || errno == EWOULDBLOCK))
                        break;
                    if (count != static_cast<ssize_t>(sizeof(event))) {
                        disconnected = true;
                        break;
                    }
                    if (event.type != EV_KEY || event.code != KEY_POWER)
                        continue;

                    const auto action = pocketPolicy.observePowerKey(
                        event.value, Clock::now());
                    if (action == KiddosControl::MusicPocketPolicy::Action::EnterPocket) {
                        if (!enterPocket())
                            std::fprintf(stderr,
                                "Could not enter Music Pocket Mode\n");
                    } else if (action == KiddosControl::MusicPocketPolicy::Action::RestoreDisplay) {
                        restorePending = true;
                        if (!restorePocketDisplay(
                                "restore display after power-key press"))
                            nextRestoreAttempt = Clock::now() +
                                                 std::chrono::seconds(1);
                    }
                }
                if (disconnected) {
                    std::fprintf(stderr, "Power-key input read failed\n");
                    releasePowerKeySession(
                        "restore display after power-key read failure");
                    nextPowerKeyAttempt = Clock::now() +
                                          std::chrono::seconds(1);
                }
            }
        }

        const auto powerAction = pocketPolicy.poll(Clock::now());
        if (powerAction ==
            KiddosControl::MusicPocketPolicy::Action::RequestPowerAction) {
            if (!pocketPolicy.pocketed() ||
                restorePocketDisplay("restore display before power action")) {
                powerActionPid = requestConfiguredPowerAction();
            } else {
                restorePending = true;
                nextRestoreAttempt = Clock::now() +
                                     std::chrono::seconds(1);
                std::fprintf(stderr,
                    "Power action deferred until display restoration succeeds\n");
            }
        }

        if (homeGesture.poll(Clock::now())) {
            std::puts("Brightness inward hold: Home requested");
            (void)KiddosControl::sendUiMessage("HOME");
        }

        applyAction(timeout.update(Clock::now()));
        if (!timeout.active() && pocketPolicy.active())
            endMusicPocketSession();
    }

    endMusicPocketSession();
    releasePowerKeyEvents(powerKeyFd);
    if (joystickFd >= 0)
        close(joystickFd);
    if (gamepadFd >= 0)
        close(gamepadFd);

    if (apply) {
        const bool brightnessRestored = writeBacklight(
            brightnessPercent, "restore normal brightness at service shutdown");
        const bool displayUnblanked = brightnessRestored && setBacklightPower(
            0, "restore display power at service shutdown");
        if (displayUnblanked) {
            pocketPolicy.resetAfterServiceRestart();
            restorePending = false;
            (void)KiddosControl::sendUiMessage("POCKET 0");
        }
    }
    if (powerActionPid > 0) {
        (void)kill(powerActionPid, SIGTERM);
        (void)waitpid(powerActionPid, nullptr, 0);
    }

    close(socketFd);
    unlink(kSocket);

    std::puts("KiddOS hardware service stopped.");
    return 0;
}
