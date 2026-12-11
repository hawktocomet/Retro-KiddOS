// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "GameDisplayProfileStore.hpp"

#include "GamePlatform.hpp"

#include <algorithm>
#include <cerrno>
#include <fcntl.h>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <map>
#include <set>
#include <sstream>
#include <sys/file.h>
#include <unistd.h>

namespace KiddosGames {
namespace {

using Profiles = std::map<std::string, GameDisplayProfile>;

bool parseEffect(const std::string& value, GameScreenEffect& result) {
    if (value == "clean") result = GameScreenEffect::Clean;
    else if (value == "soft") result = GameScreenEffect::Soft;
    else if (value == "lcd-grid") result = GameScreenEffect::LcdGrid;
    else if (value == "scanlines") result = GameScreenEffect::Scanlines;
    else if (value == "lightweight-crt")
        result = GameScreenEffect::LightweightCrt;
    else return false;
    return true;
}

bool parseScaling(const std::string& value, KiddosDisplay::Scaling& result,
                  bool* legacyInteger = nullptr) {
    if (value == "maximum-fit" || value == "fit")
        result = KiddosDisplay::Scaling::Fit;
    else if (value == "integer") {
        result = KiddosDisplay::Scaling::Fit;
        if (legacyInteger) *legacyInteger = true;
    }
    else if (value == "fill-square" || value == "stretch")
        result = KiddosDisplay::Scaling::Stretch;
    else return false;
    return true;
}

bool parsePalette(const std::string& value, GameBoyPalette& result) {
    if (value == "gbc") result = GameBoyPalette::GbcColorized;
    else if (value == "classic-green") result = GameBoyPalette::ClassicGreen;
    else if (value == "grayscale") result = GameBoyPalette::Grayscale;
    else return false;
    return true;
}

bool parseArcadeOrientation(const std::string& value,
                           ArcadeOrientation& result) {
    if (value == "horizontal") result = ArcadeOrientation::Horizontal;
    else if (value == "vertical") result = ArcadeOrientation::Vertical;
    else return false;
    return true;
}

bool validProfile(const std::string& platform,
                  const GameDisplayProfile& profile) {
    return !platform.empty() &&
        (profile.effect == GameScreenEffect::Clean ||
         profile.effect == GameScreenEffect::Soft ||
         profile.effect == GameScreenEffect::LcdGrid ||
         profile.effect == GameScreenEffect::Scanlines ||
         profile.effect == GameScreenEffect::LightweightCrt) &&
        (profile.screenScaling == KiddosDisplay::Scaling::Fit ||
         profile.screenScaling == KiddosDisplay::Scaling::Stretch) &&
        (profile.gameBoyPalette == GameBoyPalette::GbcColorized ||
         profile.gameBoyPalette == GameBoyPalette::ClassicGreen ||
         profile.gameBoyPalette == GameBoyPalette::Grayscale) &&
        (profile.arcadeOrientation == ArcadeOrientation::Horizontal ||
         profile.arcadeOrientation == ArcadeOrientation::Vertical);
}

bool loadProfiles(const std::filesystem::path& path, Profiles& output) {
    std::error_code error;
    if (!std::filesystem::exists(path, error)) {
        if (error) return false;
        output.clear();
        for (const auto& platform : GameDisplayProfileStore::platforms())
            output.emplace(platform.id,
                GameDisplayProfileStore::defaultsFor(platform.id));
        return true;
    }

    const std::string lockPath = path.string() + ".lock";
    const int lock = open(lockPath.c_str(), O_CREAT | O_RDWR | O_CLOEXEC,
                          0600);
    if (lock < 0 || flock(lock, LOCK_SH) != 0) {
        if (lock >= 0) close(lock);
        return false;
    }

    std::ifstream input(path);
    std::string magic;
    bool ok = static_cast<bool>(std::getline(input, magic)) &&
        (magic == "KIDDOS_GAME_DISPLAY_PROFILES_V1" ||
         magic == "KIDDOS_GAME_DISPLAY_PROFILES_V2");
    const bool hasArcadeOrientation =
        magic == "KIDDOS_GAME_DISPLAY_PROFILES_V2";
    Profiles loaded;
    std::string record;
    while (ok && input >> record) {
        std::string platform, bezel, effect, size, palette, orientation;
        GameDisplayProfile profile;
        if (record != "platform" ||
            !(input >> std::quoted(platform) >> std::quoted(bezel) >>
              std::quoted(effect) >> std::quoted(size) >>
              std::quoted(palette)) ||
            (bezel != "on" && bezel != "off") ||
            !parseEffect(effect, profile.effect) ||
            !parseScaling(size, profile.screenScaling) ||
            !parsePalette(palette, profile.gameBoyPalette)) {
            ok = false;
            break;
        }
        if (hasArcadeOrientation &&
            (!(input >> std::quoted(orientation)) ||
             !parseArcadeOrientation(orientation,
                                    profile.arcadeOrientation))) {
            ok = false;
            break;
        }
        profile.bezelEnabled = bezel == "on";
        const auto known = std::find_if(
            GameDisplayProfileStore::platforms().begin(),
            GameDisplayProfileStore::platforms().end(),
            [&](const GameDisplayPlatform& entry) {
                return entry.id == platform;
            });
        if (known == GameDisplayProfileStore::platforms().end() ||
            !validProfile(platform, profile) ||
            (!GameDisplayProfileStore::supportsGameBoyPalette(platform) &&
             profile.gameBoyPalette != GameBoyPalette::GbcColorized) ||
            !loaded.emplace(platform, profile).second)
            ok = false;
    }
    ok = ok && input.eof() &&
         loaded.size() == GameDisplayProfileStore::platforms().size();
    (void)flock(lock, LOCK_UN);
    close(lock);
    if (ok) output = std::move(loaded);
    return ok;
}

bool writeAll(int fd, const std::string& value) {
    std::size_t offset = 0;
    while (offset < value.size()) {
        const ssize_t written = write(fd, value.data() + offset,
                                      value.size() - offset);
        if (written < 0 && errno == EINTR) continue;
        if (written <= 0) return false;
        offset += static_cast<std::size_t>(written);
    }
    return true;
}

bool saveProfiles(const std::filesystem::path& path,
                  const Profiles& profiles) {
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (error) return false;
    const std::string lockPath = path.string() + ".lock";
    const int lock = open(lockPath.c_str(), O_CREAT | O_RDWR | O_CLOEXEC,
                          0600);
    if (lock < 0 || flock(lock, LOCK_EX) != 0) {
        if (lock >= 0) close(lock);
        return false;
    }

    std::ostringstream contents;
    contents << "KIDDOS_GAME_DISPLAY_PROFILES_V2\n";
    for (const auto& platform : GameDisplayProfileStore::platforms()) {
        const auto found = profiles.find(platform.id);
        if (found == profiles.end() ||
            !validProfile(platform.id, found->second) ||
            (!GameDisplayProfileStore::supportsGameBoyPalette(platform.id) &&
             found->second.gameBoyPalette != GameBoyPalette::GbcColorized)) {
            (void)flock(lock, LOCK_UN);
            close(lock);
            return false;
        }
        const auto& profile = found->second;
        contents << "platform " << std::quoted(platform.id) << ' '
                 << std::quoted(profile.bezelEnabled ? "on" : "off") << ' '
                 << std::quoted(GameDisplayProfileStore::effectName(
                        profile.effect)) << ' '
                 << std::quoted(GameDisplayProfileStore::scalingName(
                        profile.screenScaling)) << ' '
                 << std::quoted(GameDisplayProfileStore::paletteName(
                        profile.gameBoyPalette)) << ' '
                 << std::quoted(GameDisplayProfileStore::
                        arcadeOrientationName(profile.arcadeOrientation))
                 << '\n';
    }

    const std::string temporary = path.string() + ".tmp." +
                                  std::to_string(getpid());
    const int fd = open(temporary.c_str(), O_CREAT | O_EXCL | O_WRONLY |
                        O_CLOEXEC, 0600);
    bool ok = fd >= 0;
    if (ok) {
        ok = writeAll(fd, contents.str()) && fsync(fd) == 0;
        if (close(fd) != 0) ok = false;
    }
    if (ok && rename(temporary.c_str(), path.c_str()) != 0) ok = false;
    if (ok) {
        const int directory = open(path.parent_path().c_str(),
            O_RDONLY | O_CLOEXEC | O_DIRECTORY);
        if (directory < 0 || fsync(directory) != 0) ok = false;
        if (directory >= 0) close(directory);
    }
    if (!ok) (void)unlink(temporary.c_str());
    (void)flock(lock, LOCK_UN);
    close(lock);
    return ok;
}

} // namespace

const std::vector<GameDisplayPlatform>&
GameDisplayProfileStore::platforms() {
    static const std::vector<GameDisplayPlatform> values = [] {
        std::vector<GameDisplayPlatform> result;
        std::set<std::string> seen;
        for (const auto& spec : KiddosGames::platforms()) {
            if (seen.insert(spec.platform).second)
                result.push_back({spec.platform, spec.title});
        }
        return result;
    }();
    return values;
}

GameDisplayProfile GameDisplayProfileStore::defaultsFor(
    const std::string& platform) {
    GameDisplayProfile result;
    // KiddOS currently launches the approved LCD shader for every supported
    // core, and the square fill is the existing handheld configuration.
    result.effect = GameScreenEffect::LcdGrid;
    result.screenScaling = KiddosDisplay::Scaling::Stretch;
    result.gameBoyPalette = GameBoyPalette::GbcColorized;
    if (!supportsGameBoyPalette(platform))
        result.gameBoyPalette = GameBoyPalette::GbcColorized;
    return result;
}

bool GameDisplayProfileStore::supportsGameBoyPalette(
    const std::string& platform) {
    return platform == "gb" || platform == "gbc";
}

const char* GameDisplayProfileStore::effectName(GameScreenEffect value) {
    switch (value) {
        case GameScreenEffect::Clean: return "clean";
        case GameScreenEffect::Soft: return "soft";
        case GameScreenEffect::LcdGrid: return "lcd-grid";
        case GameScreenEffect::Scanlines: return "scanlines";
        case GameScreenEffect::LightweightCrt: return "lightweight-crt";
    }
    return "clean";
}

const char* GameDisplayProfileStore::scalingName(KiddosDisplay::Scaling value) {
    switch (value) {
        case KiddosDisplay::Scaling::Fit: return "maximum-fit";
        case KiddosDisplay::Scaling::Stretch: return "fill-square";
    }
    return "maximum-fit";
}

const char* GameDisplayProfileStore::paletteName(GameBoyPalette value) {
    switch (value) {
        case GameBoyPalette::GbcColorized: return "gbc";
        case GameBoyPalette::ClassicGreen: return "classic-green";
        case GameBoyPalette::Grayscale: return "grayscale";
    }
    return "gbc";
}

const char* GameDisplayProfileStore::arcadeOrientationName(
    ArcadeOrientation value) {
    switch (value) {
        case ArcadeOrientation::Horizontal: return "horizontal";
        case ArcadeOrientation::Vertical: return "vertical";
    }
    return "horizontal";
}

const char* GameDisplayProfileStore::shaderPath(GameScreenEffect value) {
    switch (value) {
        case GameScreenEffect::Clean: return "";
        case GameScreenEffect::Soft:
            return "/usr/share/common-shaders/bilinear.glslp";
        case GameScreenEffect::LcdGrid:
            return "/storage/.config/kiddos/retroarch/handheld-lcd.glslp";
        case GameScreenEffect::Scanlines:
            return "/usr/share/common-shaders/scanlines/scanline.glslp";
        case GameScreenEffect::LightweightCrt:
            return "/usr/share/common-shaders/crt/crt-1tap.glslp";
    }
    return "";
}

std::string GameDisplayProfileStore::gameBoyCoreOptions(
    GameBoyPalette value) {
    switch (value) {
        case GameBoyPalette::GbcColorized:
            return "gambatte_gb_colorization = \"GBC\"\n";
        case GameBoyPalette::ClassicGreen:
            return "gambatte_gb_colorization = \"internal\"\n"
                   "gambatte_gb_internal_palette = \"GB - DMG\"\n";
        case GameBoyPalette::Grayscale:
            return "gambatte_gb_colorization = \"internal\"\n"
                   "gambatte_gb_internal_palette = \"GBC - Grayscale\"\n";
    }
    return "gambatte_gb_colorization = \"GBC\"\n";
}

std::string GameDisplayProfileStore::overrideGameBoyCoreOptions(
    const std::string& existing, GameBoyPalette value) {
    const auto normalizedKey = [](std::string key) {
        const auto first = key.find_first_not_of(" \t");
        if (first == std::string::npos) return std::string();
        const auto last = key.find_last_not_of(" \t");
        return key.substr(first, last - first + 1);
    };
    const std::string overrides = gameBoyCoreOptions(value);
    std::istringstream values(overrides);
    std::map<std::string, std::string> replacements;
    std::string line;
    while (std::getline(values, line)) {
        const auto equal = line.find('=');
        if (equal != std::string::npos)
            replacements.emplace(normalizedKey(line.substr(0, equal)), line);
    }

    std::istringstream input(existing);
    std::ostringstream output;
    std::set<std::string> emitted;
    while (std::getline(input, line)) {
        const auto equal = line.find('=');
        if (equal == std::string::npos) {
            output << line << '\n';
            continue;
        }
        const auto key = normalizedKey(line.substr(0, equal));
        const auto replacement = replacements.find(key);
        if (replacement == replacements.end()) {
            output << line << '\n';
        } else if (emitted.insert(key).second) {
            output << replacement->second << '\n';
        }
    }
    for (const auto& entry : replacements)
        if (emitted.insert(entry.first).second)
            output << entry.second << '\n';
    return output.str();
}

bool GameDisplayProfileStore::profileForPlatform(
    const std::string& platform, GameDisplayProfile& profile) const {
    if (std::none_of(platforms().begin(), platforms().end(),
            [&](const auto& entry) { return entry.id == platform; }))
        return false;
    Profiles profiles;
    if (!loadProfiles(path_, profiles)) return false;
    const auto found = profiles.find(platform);
    if (found == profiles.end()) return false;
    profile = found->second;
    return true;
}

bool GameDisplayProfileStore::migrateLegacyScalingPreferences() const {
    std::error_code error;
    if (!std::filesystem::exists(path_, error)) return !error;

    Profiles profiles;
    if (!loadProfiles(path_, profiles)) return false;

    std::ifstream input(path_);
    if (!input) return false;
    std::string contents((std::istreambuf_iterator<char>(input)),
                         std::istreambuf_iterator<char>());
    if (!input.eof() && input.fail()) return false;
    if (contents.find("\"integer\"") == std::string::npos) return true;

    // parseScaling maps the obsolete integer token to Fit. Rewriting
    // the complete profile atomically preserves bezel, effects, palettes and
    // arcade orientation while removing the obsolete value.
    return saveProfiles(path_, profiles);
}

bool GameDisplayProfileStore::setProfileForPlatform(
    const std::string& platform, const GameDisplayProfile& profile) const {
    if (std::none_of(platforms().begin(), platforms().end(),
            [&](const auto& entry) { return entry.id == platform; }) ||
        !validProfile(platform, profile) ||
        (!supportsGameBoyPalette(platform) &&
         profile.gameBoyPalette != GameBoyPalette::GbcColorized))
        return false;
    Profiles profiles;
    if (!loadProfiles(path_, profiles)) return false;
    profiles[platform] = profile;
    return saveProfiles(path_, profiles);
}

} // namespace KiddosGames
