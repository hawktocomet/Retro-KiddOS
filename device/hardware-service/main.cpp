// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include <linux/joystick.h>

#include "BrightnessPolicy.hpp"
#include "MusicScreenTimeoutPolicy.hpp"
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
#include <fstream>

namespace {
volatile sig_atomic_t running = 1;

constexpr const char* kJoystick = "/dev/input/js0";
constexpr const char* kSocket = "/tmp/kiddos-hardware.sock";
constexpr const char* kBrightness =
    "/sys/class/backlight/backlight/brightness";
constexpr const char* kMaxBrightness =
    "/sys/class/backlight/backlight/max_brightness";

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

    int brightness = 50;
    int maximum = 99;

    if (!readInteger(kBrightness, brightness)) {
        std::fprintf(stderr,
                     "Cannot read current brightness; using 50 as baseline\n");
    }
    if (!readInteger(kMaxBrightness, maximum) || maximum < 1)
        maximum = 99;

    brightness = std::clamp(brightness, 1, std::min(maximum, 99));

    std::printf("KiddOS hardware service: mode=%s, brightness=%d/%d\n",
                apply ? "APPLY" : "OBSERVE ONLY", brightness, maximum);

    kiddos::VolumeController volume;
    const bool volume_ready = volume.initialize(apply);
    if (!volume_ready)
        std::fprintf(stderr,
                     "Volume controller unavailable; GPIO activity disabled\n");

    const int socketFd = openControlSocket();
    if (socketFd < 0)
        return 1;

    kiddos::MusicScreenTimeoutPolicy timeout;
    int joystickFd = -1;
    auto nextJoystickAttempt = Clock::now();

    auto writeBacklight = [&](int value, const char* reason) {
        if (!apply) {
            std::printf("Backlight %d (%s; not written)\n", value, reason);
            return;
        }
        if (!writeInteger(kBrightness, value)) {
            std::fprintf(stderr, "Backlight write failed: %s\n",
                         std::strerror(errno));
            return;
        }
        std::printf("Backlight=%d (%s)\n", value, reason);
        std::fflush(stdout);
    };

    auto applyAction = [&](Action action) {
        if (action == Action::TurnScreenOff) {
            writeBacklight(1, "music inactivity timeout");
        } else if (action == Action::TurnScreenOn) {
            writeBacklight(brightness, "music screen wake/restore");
        }
    };

    auto physicalActivity = [&](int brightnessButton) {
        const auto now = Clock::now();
        bool brightnessChanged = false;

        // Adjust saved brightness before waking so brightness buttons work
        // while the screen is off as well as while it is on.
        if (brightnessButton == 16 || brightnessButton == 17) {
            const int next = kiddos::adjustBrightness(
                brightness, maximum,
                static_cast<unsigned int>(brightnessButton));
            if (next != brightness) {
                brightness = next;
                brightnessChanged = true;
                std::printf("Brightness setting: %d\n", brightness);
            }
        }

        const Action action = timeout.physicalActivity(now);
        if (action != Action::None) {
            applyAction(action);
        } else if (brightnessChanged && !timeout.screenOff()) {
            writeBacklight(brightness, "brightness button");
        }
    };

    while (running) {
        const auto now = Clock::now();

        if (joystickFd < 0 && now >= nextJoystickAttempt) {
            joystickFd = openJoystickOnce();
            nextJoystickAttempt = now + std::chrono::seconds(1);
        }

        if (volume_ready && volume.poll())
            physicalActivity(-1);

        pollfd descriptors[2]{};
        descriptors[0] = {socketFd, POLLIN, 0};
        nfds_t descriptorCount = 1;

        if (joystickFd >= 0) {
            descriptors[1] = {joystickFd, POLLIN, 0};
            descriptorCount = 2;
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
                } else if (std::strcmp(message, "MUSIC_INACTIVE") == 0) {
                    applyAction(timeout.musicInactive());
                    std::puts("Music screen timeout disabled");
                }
            }
        }

        if (descriptorCount == 2) {
            const short events = descriptors[1].revents;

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
                        const int button =
                            (event.number == 16 || event.number == 17)
                                ? static_cast<int>(event.number)
                                : -1;
                        physicalActivity(button);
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

        applyAction(timeout.update(Clock::now()));
    }

    if (joystickFd >= 0)
        close(joystickFd);

    close(socketFd);
    unlink(kSocket);

    std::puts("KiddOS hardware service stopped.");
    return 0;
}
