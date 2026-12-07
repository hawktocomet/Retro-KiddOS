// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include <linux/joystick.h>
#include <linux/input.h>

#include "BrightnessPolicy.hpp"
#include "BrightnessSettingsStore.hpp"
#include "BrightnessLimitStore.hpp"
#include "MusicPocketDisplayPolicy.hpp"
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
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <string>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <time.h>

namespace {
volatile sig_atomic_t running = 1;

constexpr const char* kJoystick = "/dev/input/js0";
constexpr const char* kGamepadName = "GO-Super Gamepad";
constexpr const char* kSocket = "/tmp/kiddos-hardware.sock";
constexpr const char* kBrightness =
    "/sys/class/backlight/backlight/brightness";
constexpr const char* kBacklightPower =
    "/sys/class/backlight/backlight/bl_power";
constexpr const char* kActualBrightness =
    "/sys/class/backlight/backlight/actual_brightness";
constexpr const char* kMaxBrightness =
    "/sys/class/backlight/backlight/max_brightness";
constexpr const char* kBrightnessSettings =
    "/storage/.config/kiddos/brightness.conf";
constexpr const char* kPowerKeyName = "rk8xx_pwrkey";

using Clock = kiddos::MusicScreenTimeoutPolicy::Clock;
using Action = kiddos::MusicScreenTimeoutPolicy::Action;

void pocketDiag(const char* format, ...);
const char* powerActionName(KiddosControl::MusicPocketPolicy::Action action);
const char* powerKeyDecisionName(
    KiddosControl::MusicPocketPolicy::PowerKeyDecision decision);
const char* powerKeyValueName(int value);

void stop(int) { running = 0; }

void logPowerKeyEvent(
    const input_event& event, Clock::time_point receivedAt,
    const KiddosControl::MusicPocketPolicy::PowerKeyObservation& observation,
    bool pocketed) {
    using Decision = KiddosControl::MusicPocketPolicy::PowerKeyDecision;
    const auto receivedMilliseconds =
        std::chrono::duration_cast<std::chrono::milliseconds>(
            receivedAt.time_since_epoch()).count();
    const bool accepted =
        observation.decision == Decision::ShortPressAcceptedEnter ||
        observation.decision == Decision::ShortPressAcceptedRestore ||
        observation.decision == Decision::LongHoldAction;
    const bool suppressed = observation.decision ==
        Decision::ShortPressGuardSuppressed;
    char pressDuration[24] = "none";
    char guardElapsed[24] = "none";
    if (observation.hasPressDuration)
        std::snprintf(pressDuration, sizeof(pressDuration), "%lld",
                      static_cast<long long>(
                          observation.pressDuration.count()));
    if (observation.hasGuardElapsed)
        std::snprintf(guardElapsed, sizeof(guardElapsed), "%lld",
                      static_cast<long long>(observation.guardElapsed.count()));
    pocketDiag("KEY_POWER event_ts=%lld.%06ld received_mono_ms=%lld "
               "value=%d kind=%s decision=%s action=%s "
               "press_duration_ms=%s guard_elapsed_ms=%s "
               "accepted=%d suppressed=%d pocketed=%d",
               static_cast<long long>(event.time.tv_sec),
               static_cast<long>(event.time.tv_usec),
               static_cast<long long>(receivedMilliseconds), event.value,
               powerKeyValueName(event.value),
               powerKeyDecisionName(observation.decision),
               powerActionName(observation.action), pressDuration,
               guardElapsed, accepted, suppressed, pocketed);
}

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

void pocketDiag(const char* format, ...) {
    timespec wall{};
    timespec monotonic{};
    clock_gettime(CLOCK_REALTIME, &wall);
    clock_gettime(CLOCK_MONOTONIC, &monotonic);
    std::fprintf(stderr,
        "POCKET_DIAG wall=%lld.%06ld mono=%lld.%06ld ",
        static_cast<long long>(wall.tv_sec), wall.tv_nsec / 1000,
        static_cast<long long>(monotonic.tv_sec), monotonic.tv_nsec / 1000);
    va_list args;
    va_start(args, format);
    std::vfprintf(stderr, format, args);
    va_end(args);
    std::fputc('\n', stderr);
    std::fflush(stderr);
}

const char* powerActionName(KiddosControl::MusicPocketPolicy::Action action) {
    using Policy = KiddosControl::MusicPocketPolicy;
    switch (action) {
        case Policy::Action::None: return "none";
        case Policy::Action::EnterPocket: return "enter-pocket";
        case Policy::Action::RestoreDisplay: return "restore-display";
        case Policy::Action::RequestPowerAction: return "request-power-action";
    }
    return "unknown";
}

const char* powerKeyDecisionName(
    KiddosControl::MusicPocketPolicy::PowerKeyDecision decision) {
    using Decision = KiddosControl::MusicPocketPolicy::PowerKeyDecision;
    switch (decision) {
        case Decision::Inactive: return "inactive";
        case Decision::PressStarted: return "press-started";
        case Decision::DuplicatePress: return "duplicate-press";
        case Decision::ReleaseWithoutPress: return "release-without-press";
        case Decision::ReleaseAfterLongHold: return "release-after-long-hold";
        case Decision::LongPressRelease: return "long-press-release";
        case Decision::ShortPressGuardSuppressed:
            return "short-press-guard-suppressed";
        case Decision::ShortPressAcceptedEnter:
            return "short-press-accepted-enter";
        case Decision::ShortPressAcceptedRestore:
            return "short-press-accepted-restore";
        case Decision::KernelRepeat: return "kernel-repeat";
        case Decision::IgnoredValue: return "ignored-value";
        case Decision::LongHoldAction: return "long-hold-action";
    }
    return "unknown";
}

const char* powerKeyValueName(int value) {
    switch (value) {
        case 0: return "release";
        case 1: return "press";
        case 2: return "repeat";
        default: return "other";
    }
}

bool writeBacklightInteger(const char* path, int value,
                           const char* handler, const char* reason) {
    int oldPower = -1;
    int oldBrightness = -1;
    int oldActualBrightness = -1;
    const bool haveOldPower = readInteger(kBacklightPower, oldPower);
    const bool haveOldBrightness = readInteger(kBrightness, oldBrightness);
    const bool haveOldActual = readInteger(kActualBrightness,
                                           oldActualBrightness);
    pocketDiag("SYSFS_WRITE_BEGIN handler=%s reason=\"%s\" path=%s value=%d "
               "before_bl_power=%s%d before_brightness=%s%d "
               "before_actual_brightness=%s%d",
               handler, reason, path, value,
               haveOldPower ? "" : "unavailable/", oldPower,
               haveOldBrightness ? "" : "unavailable/", oldBrightness,
               haveOldActual ? "" : "unavailable/", oldActualBrightness);

    errno = 0;
    const bool written = writeInteger(path, value);
    const int writeError = written ? 0 : errno;

    int newPower = -1;
    int newBrightness = -1;
    int newActualBrightness = -1;
    const bool haveNewPower = readInteger(kBacklightPower, newPower);
    const bool haveNewBrightness = readInteger(kBrightness, newBrightness);
    const bool haveNewActual = readInteger(kActualBrightness,
                                           newActualBrightness);
    pocketDiag("SYSFS_WRITE_END handler=%s reason=\"%s\" path=%s value=%d "
               "result=%s errno=%d after_bl_power=%s%d "
               "after_brightness=%s%d after_actual_brightness=%s%d",
               handler, reason, path, value, written ? "ok" : "failed",
               writeError, haveNewPower ? "" : "unavailable/", newPower,
               haveNewBrightness ? "" : "unavailable/", newBrightness,
               haveNewActual ? "" : "unavailable/", newActualBrightness);
    errno = writeError;
    return written;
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
        if (!writeBacklightInteger(
                kBrightness, restoredBrightness, "service-startup",
                "restore persisted parent-limited logical brightness")) {
            std::fprintf(stderr,
                         "Cannot restore brightness at service startup: %s\n",
                         std::strerror(errno));
            return 1;
        }
        if (!writeBacklightInteger(
                kBacklightPower, 0, "service-startup",
                "unblank display after persisted brightness restore")) {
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

    auto writeHardwareBacklight = [&](int value, const char* reason,
                                      const char* handler) {
        if (!apply) {
            pocketDiag("SYSFS_WRITE_SKIPPED handler=%s reason=\"%s\" "
                       "path=%s value=%d mode=observe-only",
                       handler, reason, kBrightness, value);
            return true;
        }
        if (!writeBacklightInteger(kBrightness, value, handler, reason)) {
            std::fprintf(stderr, "Backlight write failed: %s\n",
                         std::strerror(errno));
            return false;
        }
        std::printf("Backlight=%d (%s)\n", value, reason);
        std::fflush(stdout);
        return true;
    };
    auto writeBacklight = [&](int percent, const char* reason,
                              const char* handler) {
        percent = std::min(percent, brightnessMaximumPercent);
        const int value = kiddos::brightnessPercentToHardware(
            percent, hardwareMaximum);
        if (!apply) {
            pocketDiag("SYSFS_WRITE_SKIPPED handler=%s reason=\"%s\" "
                       "path=%s logical_percent=%d value=%d mode=observe-only",
                       handler, reason, kBrightness, percent, value);
            return true;
        }
        if (!writeBacklightInteger(kBrightness, value, handler, reason)) {
            std::fprintf(stderr, "Backlight write failed: %s\n",
                         std::strerror(errno));
            return false;
        }
        std::printf("Backlight=%d logical=%d%% (%s)\n", value, percent,
                    reason);
        std::fflush(stdout);
        return true;
    };

    auto setBacklightPower = [&](int value, const char* reason,
                                 const char* handler) {
        if (!apply) {
            pocketDiag("SYSFS_WRITE_SKIPPED handler=%s reason=\"%s\" "
                       "path=%s value=%d mode=observe-only",
                       handler, reason, kBacklightPower, value);
            return true;
        }
        if (!writeBacklightInteger(kBacklightPower, value, handler, reason)) {
            std::fprintf(stderr, "Backlight power write failed: %s\n",
                         std::strerror(errno));
            return false;
        }
        std::printf("Backlight power=%d (%s)\n", value, reason);
        std::fflush(stdout);
        return true;
    };

    auto applyAction = [&](Action action, const char* handler) {
        const bool applied = kiddos::applyMusicScreenTimeoutAction(
            action, pocketPolicy.pocketed(), brightnessPercent,
            [&](int value, const char* reason) {
                return writeHardwareBacklight(value, reason, handler);
            },
            [&](int value, const char* reason) {
                return setBacklightPower(value, reason, handler);
            },
            [&](int percent, const char* reason) {
                return writeBacklight(percent, reason, handler);
            });
        if (!applied) {
            timeout.actionFailed(action, Clock::now());
            pocketDiag("SCREEN_TIMEOUT_ACTION_FAILED handler=%s action=%d",
                       handler, static_cast<int>(action));
            if (action == Action::TurnScreenOn) {
                restorePending = true;
                nextRestoreAttempt = Clock::now() + std::chrono::seconds(1);
            }
            return false;
        }

        timeout.actionSucceeded(action);
        if (action == Action::TurnScreenOff) {
            pocketPolicy.setPocketed(true);
            homeGesture.reset();
            (void)KiddosControl::sendUiMessage("POCKET 1");
            pocketDiag("POCKET_STATE from=0 to=1 "
                       "cause=music-inactivity-timeout result=success");
        } else if (action == Action::TurnScreenOn) {
            homeGesture.reset();
            pocketPolicy.setPocketed(false);
            (void)KiddosControl::sendUiMessage("POCKET 0");
            pocketDiag("POCKET_STATE to=0 "
                       "cause=music-screen-wake-or-session-end result=success");
        }
        return true;
    };

    auto enterPocket = [&]() {
        if (!pocketPolicy.active() || pocketPolicy.pocketed()) {
            pocketDiag("POCKET_TRANSITION_REJECTED cause=accepted-short-power-press "
                       "active=%d pocketed=%d",
                       pocketPolicy.active(), pocketPolicy.pocketed());
            return false;
        }
        pocketDiag("POCKET_TRANSITION_BEGIN from=0 to=1 "
                   "cause=accepted-short-power-press");
        if (!KiddosControl::sendUiMessage("POCKET 1")) {
            std::fprintf(stderr,
                         "Cannot notify UI before entering Pocket Mode\n");
            pocketDiag("POCKET_TRANSITION_FAILED from=0 to=1 "
                       "cause=accepted-short-power-press stage=notify-ui");
            return false;
        }
        if (!kiddos::requestMusicPocketDisplayOff(
                [&](int value, const char* reason) {
                    return setBacklightPower(value, reason, "enterPocket");
                })) {
            (void)KiddosControl::sendUiMessage("POCKET 0");
            pocketDiag("POCKET_TRANSITION_FAILED from=0 to=1 "
                       "cause=accepted-short-power-press stage=bl_power-write");
            return false;
        }
        (void)timeout.physicalActivity(Clock::now());
        pocketPolicy.setPocketed(true);
        homeGesture.reset();
        restorePending = false;
        pocketDiag("POCKET_STATE from=0 to=1 "
                   "cause=accepted-short-power-press result=success");
        std::puts("Music Pocket Mode enabled");
        return true;
    };

    auto restorePocketDisplay = [&](const char* reason) {
        const bool wasPocketed = pocketPolicy.pocketed();
        pocketDiag("DISPLAY_RESTORE_BEGIN pocketed=%d cause=\"%s\"",
                   wasPocketed, reason);
        (void)timeout.physicalActivity(Clock::now());
        if (!writeBacklight(brightnessPercent, reason,
                            "restorePocketDisplay")) {
            pocketDiag("DISPLAY_RESTORE_FAILED stage=brightness "
                       "cause=\"%s\"", reason);
            return false;
        }
        if (!setBacklightPower(0, reason, "restorePocketDisplay")) {
            pocketDiag("DISPLAY_RESTORE_FAILED stage=bl_power "
                       "cause=\"%s\"", reason);
            return false;
        }
        homeGesture.reset();
        pocketPolicy.setPocketed(false);
        restorePending = false;
        (void)KiddosControl::sendUiMessage("POCKET 0");
        pocketDiag("POCKET_STATE from=%d to=0 cause=\"%s\" result=success",
                   wasPocketed, reason);
        std::puts("Music Pocket Mode disabled; display restored");
        return true;
    };

    auto releasePowerKeySession = [&](const char* reason) {
        const bool wasPocketed = pocketPolicy.pocketed();
        pocketDiag("POWER_KEY_SESSION_RELEASE cause=\"%s\" pocketed=%d",
                   reason, wasPocketed);
        (void)pocketPolicy.endMusicSession();
        if (wasPocketed) {
            restorePending = true;
            if (!restorePocketDisplay(reason))
                nextRestoreAttempt = Clock::now() + std::chrono::seconds(1);
        }
        releasePowerKeyEvents(powerKeyFd);
    };

    auto endMusicPocketSession = [&](const char* cause) {
        const bool wasPocketed = pocketPolicy.pocketed();
        pocketDiag("MUSIC_SESSION_END cause=\"%s\" active=%d pocketed=%d",
                   cause, pocketPolicy.active(), wasPocketed);
        const Action inactivityAction = timeout.musicInactive();
        if (!wasPocketed)
            applyAction(inactivityAction, "music-session-end-timeout");
        char restoreReason[128];
        std::snprintf(restoreReason, sizeof(restoreReason),
                      "restore display after music session: %s", cause);
        releasePowerKeySession(restoreReason);
        if (powerActionPid > 0) {
            int status = 0;
            if (waitpid(powerActionPid, &status, WNOHANG) == powerActionPid)
                powerActionPid = -1;
        }
    };

    auto physicalActivity = [&](int brightnessButton, const char* handler) {
        const bool wasPocketed = pocketPolicy.pocketed();
        const bool isJoystickNoise =
            std::strcmp(handler, "joystick-button") == 0 ||
            std::strcmp(handler, "joystick-axis") == 0;
        if (!isJoystickNoise || brightnessButton >= 0)
            pocketDiag("PHYSICAL_ACTIVITY handler=%s brightness_button=%d "
                       "pocketed=%d",
                       handler, brightnessButton, wasPocketed);
        if (wasPocketed) {
            if (!isJoystickNoise || brightnessButton >= 0)
                pocketDiag("PHYSICAL_ACTIVITY_IGNORED handler=%s "
                           "reason=pocketed",
                           handler);
            return;
        }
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
            pocketDiag("SCREEN_TIMEOUT_ACTION handler=%s action=%d",
                       handler, static_cast<int>(action));
            applyAction(action, handler);
        } else if (brightnessChanged && !timeout.screenSuppressed()) {
            writeBacklight(brightnessPercent, "brightness button", handler);
        }
    };

    while (running) {
        const auto now = Clock::now();

        if (timeout.active() &&
            access(KiddosControl::kUiSocketPath, F_OK) != 0) {
            std::fprintf(stderr,
                         "UI control socket disappeared; ending music power session\n");
            endMusicPocketSession("ui-control-socket-disappeared");
        }

        if (timeout.active() && !pocketPolicy.active() &&
            powerKeyFd < 0 && now >= nextPowerKeyAttempt) {
            powerKeyFd = openPowerKeyEvents();
            nextPowerKeyAttempt = now + std::chrono::seconds(1);
            if (powerKeyFd >= 0) {
                pocketPolicy.beginMusicSession();
                if (timeout.screenOff()) {
                    pocketPolicy.setPocketed(true);
                    homeGesture.reset();
                }
                powerKeyUnavailableLogged = false;
                pocketDiag("MUSIC_SESSION_START cause=music-heartbeat "
                           "power_key_claimed=1 pocketed=%d",
                           pocketPolicy.pocketed());
                std::puts("Music-session power-key handling enabled");
                (void)KiddosControl::sendUiMessage(
                    pocketPolicy.pocketed() ? "POCKET 1" : "POCKET 0");
            } else if (!powerKeyUnavailableLogged) {
                std::fprintf(stderr,
                    "Music Pocket Mode unavailable: cannot claim %s input\n",
                    kPowerKeyName);
                powerKeyUnavailableLogged = true;
            }
        }

        if (!timeout.active() && pocketPolicy.active())
            endMusicPocketSession("music-heartbeat-expired");

        if (restorePending && now >= nextRestoreAttempt) {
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
            pocketDiag("INPUT_HANDLER handler=volume-rocker event=volume-change "
                       "pocketed=%d", pocketPolicy.pocketed());
            physicalActivity(-1, "volume-rocker");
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
                        pocketDiag("MUSIC_HEARTBEAT state=started "
                                   "cause=MUSIC_ACTIVE");
                        std::puts("Music screen timeout enabled");
                    }
                    char pocketMessage[16];
                    std::snprintf(pocketMessage, sizeof(pocketMessage),
                                  "POCKET %d",
                                  pocketPolicy.pocketed() ? 1 : 0);
                    (void)KiddosControl::sendUiMessage(pocketMessage);
                } else if (std::strcmp(message, "MUSIC_INACTIVE") == 0) {
                    pocketDiag("CONTROL_MESSAGE message=MUSIC_INACTIVE "
                               "pocketed=%d", pocketPolicy.pocketed());
                    endMusicPocketSession("music-inactive-message");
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
                    pocketDiag("CONTROL_MESSAGE message=RELOAD_BRIGHTNESS "
                               "pocketed=%d screen_suppressed=%d",
                               pocketPolicy.pocketed(),
                               timeout.screenSuppressed());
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
                        if (kiddos::mayWriteBrightnessForLimitChange(
                                pocketPolicy.pocketed(),
                                timeout.screenSuppressed()))
                            writeBacklight(brightnessPercent,
                                           "lowered parent brightness maximum",
                                           "reload-brightness");
                        else
                            pocketDiag("BRIGHTNESS_WRITE_SKIPPED "
                                       "handler=reload-brightness "
                                       "reason=policy-protected-screen "
                                       "pocketed=%d screen_suppressed=%d",
                                       pocketPolicy.pocketed(),
                                       timeout.screenSuppressed());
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
                        physicalActivity(-1, "joystick-button");
                    } else if (event.type == JS_EVENT_AXIS) {
                        physicalActivity(-1, "joystick-axis");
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
                    const bool pocketed = pocketPolicy.pocketed();
                    const bool isHomeGestureInput =
                        event.code == KiddosControl::HomeGesturePolicy::
                                          kBrightnessInward ||
                        event.code == KiddosControl::HomeGesturePolicy::
                                          kBrightnessUp ||
                        event.code == KiddosControl::HomeGesturePolicy::
                                          kBrightnessDown;
                    const bool suppressBrightness = pocketed
                        ? event.code == KiddosControl::HomeGesturePolicy::
                                            kBrightnessUp ||
                          event.code == KiddosControl::HomeGesturePolicy::
                                            kBrightnessDown
                        : homeGesture.observe(event.code, event.value,
                                              eventTime);
                    if (pocketed) {
                        homeGesture.reset();
                        if (event.code == KiddosControl::HomeGesturePolicy::
                                              kBrightnessInward)
                            pocketDiag("HOME_GESTURE_IGNORED cause=pocketed");
                    }
                    if (isHomeGestureInput ||
                        event.code == 313) {
                        pocketDiag("GAMEPAD_INPUT event_ts=%lld.%06ld "
                                   "received_mono_ms=%lld code=%u value=%d "
                                   "home_gesture_suppressed=%d "
                                   "pocketed=%d",
                                   static_cast<long long>(event.time.tv_sec),
                                   static_cast<long>(event.time.tv_usec),
                                   static_cast<long long>(
                                       std::chrono::duration_cast<
                                           std::chrono::milliseconds>(
                                               eventTime.time_since_epoch())
                                           .count()),
                                   event.code, event.value, suppressBrightness,
                                   pocketPolicy.pocketed());
                    }

                    if (!suppressBrightness &&
                        event.code == KiddosControl::HomeGesturePolicy::
                                          kBrightnessUp && event.value == 1) {
                        physicalActivity(16, "brightness-rocker-up");
                    } else if (!suppressBrightness &&
                               event.code == KiddosControl::HomeGesturePolicy::
                                                 kBrightnessDown &&
                               event.value == 1) {
                        physicalActivity(17, "brightness-rocker-down");
                    } else if (event.code == 313 && event.value == 1) {
                        const bool allowed =
                            KiddosControl::MusicPocketPolicy::
                                allowsMuteToggle(pocketPolicy.pocketed());
                        const bool accepted = allowed &&
                            muteDebounce.acceptPress(eventTime);
                        pocketDiag("MUTE_INPUT allowed=%d accepted=%d "
                                   "pocketed=%d",
                                   allowed, accepted,
                                   pocketPolicy.pocketed());
                        if (accepted && volume_ready && volume.toggleMute()) {
                            physicalActivity(-1, "mute-button");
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

                    const auto receivedAt = Clock::now();
                    const auto observation =
                        pocketPolicy.observePowerKeyDetailed(event.value,
                                                            receivedAt);
                    logPowerKeyEvent(event, receivedAt, observation,
                                     pocketPolicy.pocketed());
                    const auto action = observation.action;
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

        const auto powerPollTime = Clock::now();
        const auto powerObservation =
            pocketPolicy.pollPowerKeyDetailed(powerPollTime);
        const auto powerAction = powerObservation.action;
        if (powerAction ==
            KiddosControl::MusicPocketPolicy::Action::RequestPowerAction) {
            pocketDiag("KEY_POWER_HANDLER source=long-hold-poll "
                       "decision=%s action=%s press_duration_ms=%lld "
                       "pocketed=%d",
                       powerKeyDecisionName(powerObservation.decision),
                       powerActionName(powerAction),
                       static_cast<long long>(
                           powerObservation.pressDuration.count()),
                       pocketPolicy.pocketed());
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

        if (pocketPolicy.pocketed()) {
            homeGesture.reset();
        } else if (homeGesture.poll(Clock::now())) {
            pocketDiag("INPUT_HANDLER handler=home-rocker-hold "
                       "action=send-home-message pocketed=%d",
                       pocketPolicy.pocketed());
            std::puts("Brightness inward hold: Home requested");
            (void)KiddosControl::sendUiMessage("HOME");
        }

        applyAction(timeout.update(Clock::now()), "music-screen-timeout");
        if (!timeout.active() && pocketPolicy.active())
            endMusicPocketSession("music-screen-timeout-expired");
    }

    endMusicPocketSession("hardware-service-loop-shutdown");
    releasePowerKeyEvents(powerKeyFd);
    if (joystickFd >= 0)
        close(joystickFd);
    if (gamepadFd >= 0)
        close(gamepadFd);

    if (apply) {
        const bool brightnessRestored = writeBacklight(
            brightnessPercent,
            "restore normal brightness at service shutdown",
            "service-shutdown");
        const bool displayUnblanked = brightnessRestored && setBacklightPower(
            0, "restore display power at service shutdown",
            "service-shutdown");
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
