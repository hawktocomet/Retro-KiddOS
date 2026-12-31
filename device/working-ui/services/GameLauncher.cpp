// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "GameLauncher.hpp"
#include "GamePlatform.hpp"
#include "GameProgressStore.hpp"
#include "GameProgressTrace.hpp"
#include "GameDisplayProfileStore.hpp"
#include "GameControlCardSession.hpp"
#include "GameplayOverlayLoadTracker.hpp"
#include "GameLaunchProfile.hpp"
#include "HardwareServiceClient.hpp"
#include "RetroArchJoypadAutoconfig.hpp"
#include "RetroArchLaunchArguments.hpp"
#include "../ui/SelectHoldOverlay.hpp"
#include "../ui/SelectHoldOverlaySpec.hpp"
#include "../ui/GameplaySelectHoldCard.hpp"
#include "../ui/SystemControlOverlay.hpp"
#include "../ui/ThemePalette.hpp"

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <array>
#include <fstream>
#include <fcntl.h>
#include <signal.h>
#include <string>
#include <utility>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

namespace KiddosServices {
namespace {

constexpr const char* RETROARCH = "/usr/bin/retroarch";
constexpr const char* CORE_DIR = "/storage/cores";
constexpr const char* SYSTEM_CORE_DIR = "/usr/lib/libretro";
constexpr const char* CONFIG =
    "/storage/.config/retroarch/retroarch.cfg";
constexpr const char* ALSA_CONFIG =
    "/storage/.config/kiddos/alsa-output.conf";
constexpr const char* PROFILE_DIR =
    "/storage/.config/kiddos/retroarch";
constexpr const char* JOYPAD_AUTOCONFIG_DIR = "/storage/joypads";
constexpr const char* KIDDOS_FONT =
    "/storage/.config/emulationstation/themes/rp-pocket/art/fonts/Cabin-Bold.ttf";
constexpr const char* GAMBETTE_OPTIONS =
    "/storage/.config/retroarch/config/Gambatte/Gambatte.opt";
constexpr const char* PROGRESS_TRACE_MARKER =
    KiddosGames::ProgressTrace::kMarkerPath;

bool sendRetroArchCommand(int fd, const std::string& command) {
    if (fd < 0) return false;
    // RetroArch 1.20 on Blue accepts stdin commands but does not send the
    // GET_STATUS response through this channel. Keep each relative overlay
    // change as a standalone command; the caller spaces changes by at least
    // one display interval before advancing its local page ring.
    const std::string line = command + "\n";
    std::size_t sentTotal = 0;
    while (sentTotal < line.size()) {
        const ssize_t sent = send(fd, line.data() + sentTotal,
                                  line.size() - sentTotal, MSG_NOSIGNAL);
        if (sent < 0 && errno == EINTR) continue;
        if (sent <= 0) return false;
        sentTotal += static_cast<std::size_t>(sent);
    }
    return true;
}

std::string configValue(const std::string& path, const char* key) {
    std::ifstream input(path);
    std::string line;
    while (std::getline(input, line)) {
        const auto equal = line.find('=');
        if (equal == std::string::npos) continue;
        std::string name = line.substr(0, equal);
        name.erase(0, name.find_first_not_of(" \t"));
        const auto nameEnd = name.find_last_not_of(" \t");
        if (nameEnd != std::string::npos) name.erase(nameEnd + 1);
        if (name != key) continue;

        std::string value = line.substr(equal + 1);
        const auto first = value.find_first_not_of(" \t\r\n");
        if (first == std::string::npos) return {};
        value.erase(0, first);
        const auto last = value.find_last_not_of(" \t\r\n");
        value.erase(last + 1);
        return value;
    }
    return "<unset>";
}

void logProgressConfig(const char* label, const std::string& path) {
    if (!KiddosGames::ProgressTrace::enabled()) return;
    std::fprintf(stderr,
        "KiddOS progress trace: %s config=\"%s\" "
        "savestate_directory=%s sort_savestates_enable=%s "
        "savestate_auto_index=%s savestate_auto_load=%s "
        "savestate_auto_save=%s block_sram_overwrite=%s savefile_directory=%s "
        "config_directory=%s config_save_on_exit=%s\n",
        label, path.c_str(),
        configValue(path, "savestate_directory").c_str(),
        configValue(path, "sort_savestates_enable").c_str(),
        configValue(path, "savestate_auto_index").c_str(),
        configValue(path, "savestate_auto_load").c_str(),
        configValue(path, "savestate_auto_save").c_str(),
        configValue(path, "block_sram_overwrite").c_str(),
        configValue(path, "savefile_directory").c_str(),
        configValue(path, "config_directory").c_str(),
        configValue(path, "config_save_on_exit").c_str());
}

void logRetroArchCommandLine(pid_t child) {
    if (!KiddosGames::ProgressTrace::enabled()) return;
    const std::string path = "/proc/" + std::to_string(child) + "/cmdline";
    for (int attempt = 0; attempt < 30; ++attempt) {
        std::ifstream input(path, std::ios::binary);
        std::string commandLine((std::istreambuf_iterator<char>(input)),
                                std::istreambuf_iterator<char>());
        if (!commandLine.empty()) {
            for (auto& character : commandLine)
                if (character == '\0') character = ' ';
            std::fprintf(stderr,
                "KiddOS progress trace: process pid=%ld argv=%s\n",
                static_cast<long>(child), commandLine.c_str());
            return;
        }
        usleep(10000);
    }
    std::fprintf(stderr,
        "KiddOS progress trace: process pid=%ld cmdline-unavailable\n",
        static_cast<long>(child));
}

bool reapChild(pid_t child, int& status, bool& reaped) {
    if (reaped)
        return true;

    pid_t result;
    do {
        result = waitpid(child, &status, WNOHANG);
    } while (result < 0 && errno == EINTR);

    if (result == child) {
        reaped = true;
        return true;
    }

    if (result < 0 && errno == ECHILD) {
        status = -1;
        reaped = true;
        return true;
    }

    if (result < 0) {
        std::perror("KiddOS: waitpid for RetroArch");
        // An unexpected wait error is not a successful child exit.
        status = -1;
        reaped = true;
        return true;
    }

    return false;
}

void waitForChild(pid_t child, int& status, bool& reaped,
                  std::chrono::milliseconds timeout) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;

    while (!reaped &&
           std::chrono::steady_clock::now() < deadline) {
        if (reapChild(child, status, reaped))
            break;

        usleep(50000);
    }
}

void stopRetroArch(pid_t child, int& status, bool& reaped) {
    // SIGINT requests a normal RetroArch shutdown so the core can
    // finish writing native save data.
    if (!reaped) {
        std::printf("KiddOS: requesting RetroArch shutdown\n");
        std::fflush(stdout);

        if (kill(child, SIGINT) != 0 && errno != ESRCH)
            std::perror("KiddOS: SIGINT to RetroArch");

        waitForChild(child, status, reaped, std::chrono::seconds(10));
    }

    if (!reaped) {
        std::fprintf(stderr,
            "KiddOS: RetroArch did not exit; sending SIGTERM\n");

        if (kill(child, SIGTERM) != 0 && errno != ESRCH)
            std::perror("KiddOS: SIGTERM to RetroArch");

        waitForChild(child, status, reaped, std::chrono::seconds(1));
    }

    if (!reaped) {
        std::fprintf(stderr,
            "KiddOS: RetroArch did not stop; sending SIGKILL\n");

        if (kill(child, SIGKILL) != 0 && errno != ESRCH)
            std::perror("KiddOS: SIGKILL to RetroArch");

        while (waitpid(child, &status, 0) < 0) {
            if (errno == EINTR)
                continue;
            if (errno != ECHILD)
                std::perror("KiddOS: final waitpid for RetroArch");
            break;
        }

        reaped = true;
    }
}

bool writeTemporaryFile(const std::string& path, const std::string& contents) {
    const int fd = open(path.c_str(), O_CREAT | O_EXCL | O_WRONLY |
                        O_CLOEXEC, 0600);
    if (fd < 0) return false;
    std::size_t offset = 0;
    bool ok = true;
    while (offset < contents.size()) {
        const ssize_t count = write(fd, contents.data() + offset,
                                    contents.size() - offset);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) { ok = false; break; }
        offset += static_cast<std::size_t>(count);
    }
    if (ok && fsync(fd) != 0) ok = false;
    if (close(fd) != 0) ok = false;
    if (!ok) (void)unlink(path.c_str());
    return ok;
}

bool publishSystemControlCard(
    const KiddosGames::GameControlCardSession& session,
    const KiddosUI::SystemControlCard& card,
    const KiddosThemePalette& theme) {
    if (!session.enabled()) return false;
    std::string pixels;
    if (!KiddosUI::renderSystemOverlayPixels(KIDDOS_FONT, card.label(),
            card.fillPercent(), theme.panel, theme.accent, theme.text, pixels))
        return false;
    return session.publishPixels(pixels);
}

bool publishGameplaySelectHoldCard(
    const KiddosGames::GameControlCardSession& session, unsigned percent,
    const KiddosThemePalette& theme) {
    if (!session.enabled()) return false;
    std::string pixels;
    if (!KiddosUI::renderSystemOverlayPixels(KIDDOS_FONT,
            KiddosUI::kSelectHoldOverlayLabel, percent, theme.panel,
            theme.accent, theme.text, pixels))
        return false;
    return session.publishPixels(pixels);
}

bool writeTemporaryGameBoyOptions(const std::string& path,
                                 KiddosGames::GameBoyPalette palette) {
    std::ifstream input(GAMBETTE_OPTIONS);
    if (!input) return false;
    const std::string existing((std::istreambuf_iterator<char>(input)),
                               std::istreambuf_iterator<char>());
    if (!input.eof() && input.fail()) return false;
    return writeTemporaryFile(path,
        KiddosGames::GameDisplayProfileStore::overrideGameBoyCoreOptions(
            existing, palette));
}

bool createSafeJoypadAutoconfig(const std::string& sourceDirectory,
                                const std::string& temporaryDirectory) {
    std::error_code error;
    std::filesystem::create_directories(temporaryDirectory, error);
    if (error) return false;

    constexpr const char* profiles[] = {
        "GO-Super Gamepad.cfg", "GO-Super Gamepad_SDL.cfg"
    };
    bool foundPrimary = false;
    for (const char* name : profiles) {
        const auto source = std::filesystem::path(sourceDirectory) / name;
        std::ifstream input(source);
        if (!input) {
            if (std::string(name) == "GO-Super Gamepad.cfg")
                return false;
            continue;
        }
        const std::string contents(
            (std::istreambuf_iterator<char>(input)),
            std::istreambuf_iterator<char>());
        if (!input.eof() && input.fail()) return false;
        const auto safe =
            KiddosGames::withoutKiddosGameplayConflicts(contents);
        if (!writeTemporaryFile(
                (std::filesystem::path(temporaryDirectory) / name).string(),
                safe))
            return false;
        if (std::string(name) == "GO-Super Gamepad.cfg")
            foundPrimary = true;
    }
    return foundPrimary;
}

std::string buildSelectHoldOverlayConfig(
    const std::array<std::string, KiddosUI::kSelectHoldOverlayFrameCount>& pages) {
    std::ostringstream config;
    config << "overlays = " << pages.size() << '\n';
    for (std::size_t index = 0; index < pages.size(); ++index) {
        config << "overlay" << index << "_name = \"KiddOS Select Hold "
               << index << "\"\n"
               << "overlay" << index << "_overlay = \""
               << pages[index] << "\"\n"
               << "overlay" << index << "_full_screen = true\n"
               << "overlay" << index << "_descs = 0\n";
    }
    return config.str();
}

bool createRuntimeProfile(const std::string& baseProfile,
                          const KiddosGames::ProgressLaunch& progress,
                          const KiddosGames::GameDisplayProfile& display,
                          const std::string& platform,
                          const std::filesystem::path& rom,
                          const KiddosThemePalette& theme,
                          std::string& runtimeProfile,
                          std::string& coreOptionsPath,
                          std::string& overlayConfigPath,
                          std::string& overlayAssetsDirectory,
                          std::string& joypadAutoconfigDir,
                          bool& selectHoldOverlayReady,
                          std::string& shaderPath) {
    KiddosGames::GameDisplayProfile effectiveDisplay = display;
    std::ifstream input(baseProfile);
    if (!input) return false;
    std::string profile((std::istreambuf_iterator<char>(input)),
                        std::istreambuf_iterator<char>());
    if (!input.eof() && input.fail()) return false;

    std::error_code error;
    std::filesystem::create_directories(
        progress.statePath.parent_path(), error);
    if (error) return false;

    const std::string path = "/tmp/kiddos-retroarch-" +
        std::to_string(static_cast<long long>(getpid())) + ".cfg";
    const std::string suffix = std::to_string(
        static_cast<long long>(getpid()));
    joypadAutoconfigDir = "/tmp/kiddos-retroarch-joypads-" + suffix;
    if (!createSafeJoypadAutoconfig(JOYPAD_AUTOCONFIG_DIR,
                                    joypadAutoconfigDir))
        return false;
    if (KiddosGames::GameDisplayProfileStore::supportsGameBoyPalette(platform)) {
        coreOptionsPath = "/tmp/kiddos-gambatte-options-" + suffix + ".opt";
        if (!writeTemporaryGameBoyOptions(coreOptionsPath,
                                           display.gameBoyPalette)) {
            coreOptionsPath.clear();
            return false;
        }
    }
    const std::string overlayDirectory =
        "/tmp/kiddos-gameplay-overlay-" + suffix;
    overlayAssetsDirectory = overlayDirectory;
    std::filesystem::create_directories(overlayDirectory, error);
    if (error) return false;
    (void)shaderPath;
    effectiveDisplay.bezelEnabled = false;
    KiddosGames::GameplayViewportResolution viewport;
    if (!KiddosGames::resolveGameplayViewport(
            platform, effectiveDisplay, viewport, 720, 720)) {
        std::fprintf(stderr,
            "KiddOS: gameplay viewport could not be resolved; using full-screen fallback\n");
        effectiveDisplay.screenScaling = KiddosDisplay::Scaling::Stretch;
        if (!KiddosGames::resolveGameplayViewport(
                platform, effectiveDisplay, viewport, 720, 720))
            return false;
    }
    std::array<std::string, KiddosUI::kSelectHoldOverlayFrameCount> pages{};
    bool overlayReady = access(KIDDOS_FONT, R_OK) == 0;
    for (std::size_t index = 0; overlayReady && index < pages.size(); ++index) {
        pages[index] = (std::filesystem::path(overlayDirectory) /
            ("page-" + std::to_string(index) + ".png")).string();
        const unsigned percent = index == 0 ? 0 :
            static_cast<unsigned>(index - 1) *
            KiddosUI::kSelectHoldOverlayFramePercent;
        overlayReady = KiddosUI::saveSelectHoldOverlayFrame(
            pages[index], KIDDOS_FONT, theme.panel, theme.accent, theme.text,
            percent, index != 0);
    }
    if (!overlayReady) {
        std::fprintf(stderr,
            "KiddOS: Select-hold overlay assets unavailable; continuing with gameplay\n");
        std::error_code ignored;
        std::filesystem::remove_all(overlayDirectory, ignored);
        overlayConfigPath.clear();
    } else {
        overlayConfigPath = (std::filesystem::path(overlayDirectory) /
                             "overlay.cfg").string();
        const auto overlay = buildSelectHoldOverlayConfig(pages);
        if (!writeTemporaryFile(overlayConfigPath, overlay)) {
            overlayConfigPath.clear();
            std::error_code ignored;
            std::filesystem::remove_all(overlayDirectory, ignored);
        } else {
            selectHoldOverlayReady = true;
        }
    }

    const std::string config = KiddosGames::buildRuntimeProfileConfig(
        profile, progress, &effectiveDisplay, coreOptionsPath,
        overlayConfigPath, joypadAutoconfigDir, &viewport,
        KiddosGames::blockSramOverwriteForGame(platform, rom));
    if (!writeTemporaryFile(path, config)) {
        return false;
    }
    runtimeProfile = path;
    return true;
}

} // namespace

bool launchGame(const Game& game,
                KiddosControl::HardwareControlChannel& controls,
                KiddosInput::SelectHoldMonitor& selectHold,
                const KiddosThemePalette& theme) {
    if (!game.available || game.rom.empty()) {
        std::fprintf(stderr,
            "KiddOS: refusing invalid or unsupported game slot\n");
        return false;
    }

    const auto core = KiddosGames::installedCore(
        std::vector<std::filesystem::path>{CORE_DIR, SYSTEM_CORE_DIR},
        game.platform);
    const auto profileName = KiddosGames::profileForPlatform(game.platform);
    if (core.empty() || profileName.empty()) {
        std::fprintf(stderr,
            "KiddOS: no supported installed core for platform %s\n",
            game.platform.c_str());
        return false;
    }

    if (access(RETROARCH, X_OK) != 0) {
        std::fprintf(stderr,
            "KiddOS: RetroArch is unavailable: %s\n", RETROARCH);
        return false;
    }

    if (access(core.c_str(), R_OK) != 0) {
        std::fprintf(stderr,
            "KiddOS: required RetroArch core is unavailable: %s\n",
            core.c_str());
        return false;
    }

    if (access(CONFIG, R_OK) != 0) {
        std::fprintf(stderr,
            "KiddOS: RetroArch configuration is unavailable: %s\n",
            CONFIG);
        return false;
    }

    std::string profile =
        std::string(PROFILE_DIR) + "/" + profileName + ".cfg";
    if (access(profile.c_str(), R_OK) != 0 &&
        game.platform != "gb" && game.platform != "gbc") {
        // The shipped GB profile is the shared Kid Mode safety overlay for
        // systems that do not have a core-specific overlay yet.
        profile = std::string(PROFILE_DIR) + "/gb.cfg";
    }
    if (access(profile.c_str(), R_OK) != 0) {
        std::fprintf(stderr,
            "KiddOS: RetroArch profile is unavailable: %s\n",
            profile.c_str());
        return false;
    }

    if (access(game.rom.c_str(), R_OK) != 0) {
        std::fprintf(stderr,
            "KiddOS: game ROM is missing or unreadable: %s\n",
            game.rom.c_str());
        return false;
    }

    KiddosGames::ProgressStore progressStore;
    const auto progress = progressStore.prepare(game.rom, core);
    if (progress.statePath.empty()) {
        std::fprintf(stderr, "KiddOS: %s; refusing game launch without a verified "
                     "automatic save-state path\n",
                     KiddosGames::progressIssueMessage(progress.issue));
        return false;
    }
    if (progress.preserveExistingState) {
        std::fprintf(stderr,
            "KiddOS: preserving unverified automatic state for %s "
            "(auto-load=%d, auto-save=%d)\n",
            game.name.c_str(), progress.autoLoad, progress.autoSave);
    }

    KiddosGames::GameDisplayProfileStore displayStore;
    KiddosGames::GameDisplayProfile display =
        KiddosGames::GameDisplayProfileStore::defaultsFor(game.platform);
    if (!displayStore.profileForPlatform(game.platform, display)) {
        std::fprintf(stderr,
            "KiddOS: game display profile unavailable or invalid for %s; using current handheld defaults\n",
            game.platform.c_str());
        display = KiddosGames::GameDisplayProfileStore::defaultsFor(
            game.platform);
    }
    std::string shaderPath =
        KiddosGames::GameDisplayProfileStore::shaderPath(display.effect);
    if (!shaderPath.empty() && access(shaderPath.c_str(), R_OK) != 0) {
        std::fprintf(stderr,
            "KiddOS: selected shader is not installed for %s; using the validated LCD preset\n",
            game.platform.c_str());
        display.effect = KiddosGames::GameScreenEffect::LcdGrid;
        shaderPath = KiddosGames::GameDisplayProfileStore::shaderPath(
            display.effect);
        if (access(shaderPath.c_str(), R_OK) != 0) {
            display.effect = KiddosGames::GameScreenEffect::Clean;
            shaderPath.clear();
        }
    }

    std::string runtimeProfile;
    std::string coreOptionsPath;
    std::string overlayConfigPath;
    std::string overlayAssetsDirectory;
    std::string joypadAutoconfigDir;
    bool selectHoldOverlayReady = false;
    if (!createRuntimeProfile(profile, progress, display,
                              game.platform, game.rom, theme, runtimeProfile,
                              coreOptionsPath, overlayConfigPath,
                              overlayAssetsDirectory, joypadAutoconfigDir,
                              selectHoldOverlayReady, shaderPath)) {
        std::error_code cleanupError;
        if (!coreOptionsPath.empty())
            std::filesystem::remove(coreOptionsPath, cleanupError);
        if (!overlayConfigPath.empty())
            std::filesystem::remove(overlayConfigPath, cleanupError);
        if (!overlayAssetsDirectory.empty())
            std::filesystem::remove_all(overlayAssetsDirectory, cleanupError);
        if (!joypadAutoconfigDir.empty())
            std::filesystem::remove_all(joypadAutoconfigDir, cleanupError);
        std::fprintf(stderr,
            "KiddOS: could not prepare game progress settings; refusing launch\n");
        return false;
    }

    const bool progressTrace =
        KiddosGames::ProgressTrace::enabled();
    const auto launchArguments = KiddosGames::buildRetroArchLaunchArguments(
        CONFIG, runtimeProfile, shaderPath, core.string(), game.rom,
        progressTrace);
    std::vector<char*> launchArgv;
    launchArgv.reserve(launchArguments.size() + 1);
    for (const auto& argument : launchArguments)
        launchArgv.push_back(const_cast<char*>(argument.c_str()));
    launchArgv.push_back(nullptr);
    if (progressTrace) {
        const auto autoState =
            std::filesystem::path(progress.statePath.string() + ".auto");
        std::fprintf(stderr,
            "KiddOS progress trace: launcher game=\"%s\" platform=%s "
            "rom=\"%s\" core=\"%s\" mode=%s "
            "state_base=\"%s\" automatic_state=\"%s\" "
            "savestate_directory=\"%s\" sorted=%d\n",
            game.name.c_str(), game.platform.c_str(), game.rom.c_str(),
            core.c_str(),
            progress.mode == KiddosGames::ProgressMode::FreshStart
                ? "fresh-start" : "resume",
            progress.statePath.c_str(), autoState.c_str(),
            progress.savestateDirectory.c_str(),
            progress.sortSavestates ? 1 : 0);
        logProgressConfig("base", CONFIG);
        logProgressConfig("runtime-overlay", runtimeProfile);
        std::fprintf(stderr,
            "KiddOS progress trace: exec program=%s config=%s "
            "appendconfig=%s shader=%s core=%s rom=%s "
            "verbose=%d HOME=%s\n",
            RETROARCH, CONFIG, runtimeProfile.c_str(), shaderPath.c_str(),
            core.c_str(), game.rom.c_str(),
            access(PROGRESS_TRACE_MARKER, R_OK) == 0 ? 1 : 0,
            std::getenv("HOME") ? std::getenv("HOME") : "<unset>");
    }

    // RetroArch can open its ALSA device and produce a frame immediately.
    // Ask the hardware service to reload the authoritative parent setting,
    // close the shared output guard, apply and verify the capped mixer value,
    // then acknowledge before creating the child process.
    KiddosServices::HardwareServiceClient hardwareService;
    if (!hardwareService.prepareGameplayAudio()) {
        std::fprintf(stderr,
            "KiddOS: gameplay audio level could not be verified; refusing to launch game\n");
        std::error_code cleanupError;
        std::filesystem::remove(runtimeProfile, cleanupError);
        if (!coreOptionsPath.empty())
            std::filesystem::remove(coreOptionsPath, cleanupError);
        if (!overlayConfigPath.empty())
            std::filesystem::remove(overlayConfigPath, cleanupError);
        if (!overlayAssetsDirectory.empty())
            std::filesystem::remove_all(overlayAssetsDirectory, cleanupError);
        if (!joypadAutoconfigDir.empty())
            std::filesystem::remove_all(joypadAutoconfigDir, cleanupError);
        return false;
    }
    std::fprintf(stderr,
        "KiddOS: verified current parent audio policy before RetroArch launch\n");

    int commandSockets[2] = {-1, -1};
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0,
                   commandSockets) != 0) {
        std::error_code error;
        std::filesystem::remove(runtimeProfile, error);
        if (!coreOptionsPath.empty())
            std::filesystem::remove(coreOptionsPath, error);
        if (!overlayConfigPath.empty())
            std::filesystem::remove(overlayConfigPath, error);
        if (!overlayAssetsDirectory.empty())
            std::filesystem::remove_all(overlayAssetsDirectory, error);
        if (!joypadAutoconfigDir.empty())
            std::filesystem::remove_all(joypadAutoconfigDir, error);
        std::perror("KiddOS: create local RetroArch command pipe");
        return false;
    }

    std::printf("KiddOS: launching %s (%s, %s)\n",
                game.name.c_str(), game.platform.c_str(),
                core.filename().c_str());
    std::fflush(stdout);

    KiddosGames::GameControlCardSession controlCard;
    const pid_t child = fork();

    if (child == 0) {
        close(commandSockets[0]);
        if (dup2(commandSockets[1], STDIN_FILENO) < 0)
            _exit(126);
        if (commandSockets[1] != STDIN_FILENO)
            close(commandSockets[1]);
        if (setenv("ALSA_CONFIG_PATH", ALSA_CONFIG, 1) != 0)
            _exit(126);

        KiddosGames::execWithGameControlOverlay(
            controlCard, RETROARCH, launchArgv.data());

        std::perror("KiddOS: exec RetroArch");
        _exit(127);
    }

    if (child < 0) {
        close(commandSockets[0]);
        close(commandSockets[1]);
        std::error_code error;
        std::filesystem::remove(runtimeProfile, error);
        if (!coreOptionsPath.empty())
            std::filesystem::remove(coreOptionsPath, error);
        if (!overlayConfigPath.empty())
            std::filesystem::remove(overlayConfigPath, error);
        if (!overlayAssetsDirectory.empty())
            std::filesystem::remove_all(overlayAssetsDirectory, error);
        if (!joypadAutoconfigDir.empty())
            std::filesystem::remove_all(joypadAutoconfigDir, error);

        std::perror("KiddOS: fork for RetroArch");
        return false;
    }

    close(commandSockets[1]);
    const int commandFd = commandSockets[0];

    logRetroArchCommandLine(child);

    bool requestedExit = false;
    bool childReaped = false;
    KiddosUI::SelectHoldOverlaySequence overlaySequence;
    KiddosUI::SystemControlOverlay systemControl;
    using ControlClock = KiddosUI::SystemControlOverlay::Clock;
    auto lastControlEvent = ControlClock::time_point{};
    auto nextControlMessage = ControlClock::time_point{};
    bool controlPending = false;
    bool themedCardVisible = false;
    bool themedCardFailed = false;
    bool overlayLoadChecked = !controlCard.enabled();
    bool overlayLibraryMapped = false;
    KiddosGames::GameplayOverlayLoadTracker overlayLoadTracker;
    bool overlayCommandAvailable = true;
    KiddosUI::GameplaySelectHoldCardState selectHoldCard;
    const auto checkOverlayLibrary = [&]() {
        if (overlayLoadChecked) return overlayLibraryMapped;
        const auto now = KiddosGames::GameplayOverlayLoadTracker::Clock::now();
        if (!overlayLoadTracker.shouldCheck(now)) return false;
        const std::string mapsPath = "/proc/" + std::to_string(child) +
            "/maps";
        std::ifstream maps(mapsPath);
        std::string line;
        while (std::getline(maps, line)) {
            if (line.find(controlCard.hookPath()) != std::string::npos) {
                overlayLibraryMapped = true;
                break;
            }
        }
        if (overlayLibraryMapped) {
            (void)overlayLoadTracker.observe(now, true);
            overlayLoadChecked = true;
            std::fprintf(stderr,
                "KiddOS game overlay injection: loaded=yes library=%s "
                "process=%ld\n",
                controlCard.hookPath(), static_cast<long>(child));
        } else if (overlayLoadTracker.observe(now, false) ==
                   KiddosGames::GameplayOverlayLoadTracker::State::Unavailable) {
            overlayLoadChecked = true;
            std::fprintf(stderr,
                "KiddOS game overlay injection: loaded=no "
                "reason=library-absent-after-loader-grace library=%s "
                "process=%ld fallback=retroarch-overlay-sequence\n",
                controlCard.hookPath(), static_cast<long>(child));
            controlCard.clear();
            themedCardFailed = true;
        }
        return overlayLibraryMapped;
    };
    const auto selectOverlayPage = [&](unsigned page) {
        overlaySequence.requestPage(page);
    };
    const auto advanceOverlayPage = [&]() {
        if (!selectHoldOverlayReady || !overlaySequence.needsAdvance()) return;
        // OVERLAY_NEXT is relative and Blue can coalesce rapid commands.
        // Advance only one page per loop; while a hold is active or its ring
        // is resetting, the loop waits the target-verified 50 ms interval.
        // A new hold stays hidden until the canceled ring reaches page zero.
        if (overlayCommandAvailable &&
            sendRetroArchCommand(commandFd, "OVERLAY_NEXT"))
            overlaySequence.recordAdvance();
        else if (overlayCommandAvailable) {
            overlayCommandAvailable = false;
            std::fprintf(stderr,
                "KiddOS: RetroArch overlay command could not be sent; "
                "disabling hold overlay updates\n");
        }
    };
    int status = 0;

    while (!childReaped) {
        if (reapChild(child, status, childReaped))
            break;

        const auto holdNow = KiddosInput::SelectHoldPolicy::Clock::now();
        if (selectHold.pollHomeRequest(holdNow)) {
            requestedExit = true;
            controlCard.clear();
            selectOverlayPage(KiddosUI::kSelectHoldOverlayFrameCount - 1);
            advanceOverlayPage();
            usleep(50000);
            std::puts("KiddOS: Select hold requested Home from game");
            break;
        }
        const bool holdOverlayVisible = overlaySequence.updateHoldVisibility(
            selectHold.overlayActive(holdNow));
        const unsigned progress = holdOverlayVisible
            ? selectHold.progressPercent(holdNow) : 0;
        const auto holdCardAction = selectHoldCard.update(
            holdOverlayVisible, progress);

        KiddosControl::Event controlEvent;
        while (controls.receive(controlEvent)) {
            if (systemControl.update(controlEvent, holdNow)) {
                lastControlEvent = holdNow;
                controlPending = true;
            }
        }
        // RetroArch 1.20's stock SHOW_MSG is queued rather than replaceable.
        // Coalesce repeated presses and throttle the native text fallback
        // to avoid a backlog of stale levels or disturbing the hold ring.
        const auto* card = systemControl.current(holdNow, selectHold.selectDown());
        if ((card || holdOverlayVisible) && controlCard.enabled() &&
            !overlayLoadChecked)
            (void)checkOverlayLibrary();

        const bool useSystemCard = controlCard.enabled() &&
            overlayLoadChecked && overlayLibraryMapped && !themedCardFailed;
        if (useSystemCard) {
            if (holdCardAction ==
                KiddosUI::GameplaySelectHoldCardAction::Publish) {
                if (publishGameplaySelectHoldCard(controlCard, progress,
                                                   theme)) {
                    themedCardVisible = true;
                } else {
                    controlCard.clear();
                    themedCardVisible = false;
                    themedCardFailed = true;
                    std::fprintf(stderr,
                        "KiddOS: gameplay hold card publish failed; "
                        "using RetroArch overlay sequence\n");
                }
            } else if (holdCardAction ==
                       KiddosUI::GameplaySelectHoldCardAction::Clear) {
                controlCard.clear();
                themedCardVisible = false;
            }
        }

        // Keep the legacy RetroArch page sequence as the fallback for builds
        // where the validated preload hook cannot be used. The normal Hold
        // Select path publishes the already-tested themed system card, which
        // clears on the first released-input iteration and starts at zero on
        // the next attempt.
        if (!useSystemCard || themedCardFailed) {
            selectOverlayPage(KiddosUI::selectHoldOverlayPage(
                progress, holdOverlayVisible));
            advanceOverlayPage();
        }
        if (controlCard.enabled() && !themedCardFailed) {
            if (card && (controlPending || !themedCardVisible)) {
                if (publishSystemControlCard(controlCard, *card, theme)) {
                    themedCardVisible = true;
                    controlPending = false;
                } else {
                    if (themedCardVisible) controlCard.clear();
                    themedCardVisible = false;
                    themedCardFailed = true;
                    controlPending = true;
                    std::fprintf(stderr, "KiddOS: game card unavailable; using native message fallback\n");
                }
            } else if (!card && themedCardVisible && !holdOverlayVisible) {
                controlCard.clear();
                themedCardVisible = false;
            }
        } else if (controlPending && card && holdNow >= nextControlMessage &&
            holdNow - lastControlEvent >= std::chrono::milliseconds(120)) {
            (void)sendRetroArchCommand(commandFd, "SHOW_MSG " + card->fallbackLabel());
            controlPending = false;
            nextControlMessage = holdNow + std::chrono::milliseconds(3200);
        }
        if (!systemControl.current(holdNow)) controlPending = false;
        if (requestedExit)
            break;
        usleep(selectHoldOverlayReady &&
                       (selectHold.selectDown() ||
                        !overlaySequence.atBasePage())
                   ? KiddosUI::kSelectHoldOverlayUpdateMilliseconds * 1000U
                   : 50000U);
    }

    controlCard.clear();
    if (requestedExit)
        stopRetroArch(child, status, childReaped);
    close(commandFd);

    if (progressTrace) {
        std::fprintf(stderr,
            "KiddOS progress trace: launcher exit game=\"%s\" "
            "rom=\"%s\" requested_exit=%d reaped=%d wait_status=%d "
            "normal_exit=%d exit_code=%d signaled=%d signal=%d\n",
            game.name.c_str(), game.rom.c_str(), requestedExit ? 1 : 0,
            childReaped ? 1 : 0, status, WIFEXITED(status) ? 1 : 0,
            WIFEXITED(status) ? WEXITSTATUS(status) : -1,
            WIFSIGNALED(status) ? 1 : 0,
            WIFSIGNALED(status) ? WTERMSIG(status) : 0);
    }

    std::error_code removeError;
    std::filesystem::remove(runtimeProfile, removeError);
    if (!coreOptionsPath.empty())
        std::filesystem::remove(coreOptionsPath, removeError);
    if (!overlayConfigPath.empty())
        std::filesystem::remove(overlayConfigPath, removeError);
    if (!overlayAssetsDirectory.empty())
        std::filesystem::remove_all(overlayAssetsDirectory, removeError);
    if (!joypadAutoconfigDir.empty())
        std::filesystem::remove_all(joypadAutoconfigDir, removeError);

    if (!childReaped)
        return false;

    if (WIFEXITED(status) && WEXITSTATUS(status) == 0 &&
        progressStore.recordSuccessfulExit(game.rom, core, progress)) {
        std::printf("KiddOS: automatic game progress saved\n");
        std::fflush(stdout);
    } else if (progress.autoSave) {
        std::fprintf(stderr,
            "KiddOS: automatic game checkpoint was not verified "
            "for %s (core=%s, status=%d, state=%s.auto)\n",
            game.name.c_str(), core.filename().c_str(), status,
            progress.statePath.c_str());
    }

    if (requestedExit) {
        std::printf(
            "KiddOS: game closed; returning to library\n");
        std::fflush(stdout);
        return true;
    }

    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        std::fprintf(stderr,
            "KiddOS: RetroArch exited abnormally (status %d)\n",
            status);
        return false;
    }

    std::printf("KiddOS: game exited; returning to library\n");
    std::fflush(stdout);
    return true;
}

} // namespace KiddosServices
