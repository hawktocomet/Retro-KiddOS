// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "GameAssistanceStore.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

namespace KiddosGames {
namespace {

// Each entry is tied to a No-Intro raw-ROM MD5 at the same pinned libretro-
// database revision as the included .cht files. Compressed arcade sets and
// filename-only matches are deliberately excluded.
std::vector<CheatCatalogEntry> defaultCatalog() {
    return {
    {"Bubble Bobble (USA, Europe)", "gb",
     "11c49d405eef2174d9c14682204bb458", "Gambatte",
     "gambatte_libretro.so",
     "Nintendo - Game Boy/Bubble Bobble (USA, Europe).cht"},
    {"Captain America and the Avengers (USA)", "gb",
     "dd5d45d9f8722f8ded9ab85097daa4e5", "Gambatte",
     "gambatte_libretro.so",
     "Nintendo - Game Boy/Captain America and the Avengers (USA).cht"},
    {"Choplifter II - Rescue & Survive (USA)", "gb",
     "d5f88d0799c85b6d59f12542da403691", "Gambatte",
     "gambatte_libretro.so",
     "Nintendo - Game Boy/Choplifter II - Rescue _ Survive (USA).cht"},
    {"Kirby's Dream Land (USA, Europe)", "gb",
     "a66e4918edcd042ec171a57fe3ce36c3", "Gambatte",
     "gambatte_libretro.so",
     "Nintendo - Game Boy/Kirby's Dream Land (USA, Europe).cht"},
    {"Teenage Mutant Ninja Turtles - Fall of the Foot Clan (USA)", "gb",
     "ad868e84fb6071a3b6a211d16e6cbb66", "Gambatte",
     "gambatte_libretro.so",
     "Nintendo - Game Boy/Teenage Mutant Ninja Turtles - Fall of the Foot Clan (USA).cht"},
    {"Game & Watch Gallery 3 (USA, Europe) (SGB Enhanced) (GB Compatible)",
     "gbc", "f1bb0127347994b46258adbda0dc0b16", "Gambatte",
     "gambatte_libretro.so",
     "Nintendo - Game Boy Color/Game _ Watch Gallery 3 (USA, Europe) (SGB Enhanced) (GB Compatible).cht"},
    {"Microsoft - The 6 in 1 Puzzle Collection Entertainment Pack (USA)",
     "gbc", "45a4cefca0b17ca193869bf6d6134d7c", "Gambatte",
     "gambatte_libretro.so",
     "Nintendo - Game Boy Color/Microsoft - The 6 in 1 Puzzle Collection Entertainment Pack (USA).cht"},
    };
}

std::string trim(std::string value) {
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}

std::uint64_t stableHash(const std::string& value) {
    std::uint64_t hash = 14695981039346656037ULL;
    for (unsigned char byte : value) {
        hash ^= byte;
        hash *= 1099511628211ULL;
    }
    return hash;
}

std::string hashText(std::uint64_t value) {
    std::ostringstream output;
    output << std::hex << value;
    return output.str();
}

std::string decodeEntities(std::string value) {
    const std::pair<const char*, const char*> entities[] = {
        {"&amp;", "&"}, {"&quot;", "\""}, {"&#39;", "'"},
        {"&apos;", "'"}, {"&lt;", "<"}, {"&gt;", ">"}
    };
    for (const auto& entity : entities) {
        std::size_t at = 0;
        while ((at = value.find(entity.first, at)) != std::string::npos) {
            value.replace(at, std::char_traits<char>::length(entity.first),
                          entity.second);
            at += std::char_traits<char>::length(entity.second);
        }
    }
    return value;
}

std::string quotedValue(const std::string& value) {
    const auto first = value.find('"');
    const auto last = value.rfind('"');
    if (first == std::string::npos || last <= first) return {};
    std::string decoded;
    bool escaped = false;
    for (std::size_t index = first + 1; index < last; ++index) {
        const char c = value[index];
        if (escaped) {
            decoded.push_back(c);
            escaped = false;
        } else if (c == '\\') {
            escaped = true;
        } else {
            decoded.push_back(c);
        }
    }
    if (escaped) decoded.push_back('\\');
    return decodeEntities(decoded);
}

bool isRecommended(const std::string& description) {
    std::string lower = description;
    std::transform(lower.begin(), lower.end(), lower.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const char* terms[] = {"invincib", "infinite", "unlimited", "never lose",
                           "can't lose", "cannot lose"};
    return std::any_of(std::begin(terms), std::end(terms),
        [&](const char* term) { return lower.find(term) != std::string::npos; });
}

std::string escapeConfig(const std::string& value) {
    std::string result;
    result.reserve(value.size());
    for (char c : value) {
        if (c == '\\' || c == '"') result.push_back('\\');
        result.push_back(c);
    }
    return result;
}

bool writeAtomic(const std::filesystem::path& path,
                 const std::string& content) {
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (error) return false;
    auto temporary = path;
    temporary += ".tmp-" + std::to_string(static_cast<long long>(getpid()));
    {
        std::ofstream output(temporary, std::ios::trunc);
        if (!output) return false;
        output << content;
        output.flush();
        if (!output) {
            std::filesystem::remove(temporary, error);
            return false;
        }
    }
    std::filesystem::rename(temporary, path, error);
    if (error) {
        std::filesystem::remove(temporary, error);
        return false;
    }
    return true;
}

bool pathRelativeTo(const std::filesystem::path& root,
                    const std::filesystem::path& path,
                    std::filesystem::path& relative) {
    std::error_code error;
    const auto canonicalRoot = std::filesystem::weakly_canonical(root, error);
    if (error) return false;
    const auto canonicalPath = std::filesystem::weakly_canonical(path, error);
    if (error) return false;
    relative = canonicalPath.lexically_relative(canonicalRoot);
    if (relative.empty() || relative.is_absolute()) return false;
    for (const auto& part : relative)
        if (part == "..") return false;
    return true;
}

} // namespace

GameAssistanceStore::GameAssistanceStore(
    std::filesystem::path configRoot,
    std::filesystem::path cheatDataRoot,
    std::filesystem::path romRoot)
    : configRoot_(std::move(configRoot)),
      cheatDataRoot_(std::move(cheatDataRoot)),
      romRoot_(std::move(romRoot)),
      catalog_(defaultCatalog()) {}

GameAssistanceStore::GameAssistanceStore(
    std::filesystem::path configRoot,
    std::filesystem::path cheatDataRoot,
    std::filesystem::path romRoot,
    std::vector<CheatCatalogEntry> catalog)
    : configRoot_(std::move(configRoot)),
      cheatDataRoot_(std::move(cheatDataRoot)),
      romRoot_(std::move(romRoot)),
      catalog_(std::move(catalog)) {}

bool GameAssistanceStore::easyMode() const {
    std::ifstream input(configRoot_ / "easy-mode.conf");
    std::string header, value;
    return std::getline(input, header) && header == "KIDDOS_EASY_MODE_V1" &&
           std::getline(input, value) && value == "ON";
}

bool GameAssistanceStore::setEasyMode(bool enabled) const {
    return writeAtomic(configRoot_ / "easy-mode.conf",
        std::string("KIDDOS_EASY_MODE_V1\n") + (enabled ? "ON\n" : "OFF\n"));
}

bool GameAssistanceStore::toggleEasyMode() const {
    return setEasyMode(!easyMode());
}

bool GameAssistanceStore::setGameEnabled(
    const std::filesystem::path& rom, bool enabled) const {
    const auto id = identity(rom);
    if (id.empty()) return false;
    return writeAtomic(gameEnabledPath(id),
        std::string("KIDDOS_GAME_ASSISTANCE_ENABLED_V1\n") +
        (enabled ? "ON\n" : "OFF\n"));
}

bool GameAssistanceStore::toggleGameEnabled(
    const std::filesystem::path& rom) const {
    bool enabled = false;
    if (!loadGameEnabled(rom, enabled)) return false;
    return setGameEnabled(rom, !enabled);
}

std::string GameAssistanceStore::md5File(
    const std::filesystem::path& path) {
    int descriptors[2]{};
    if (pipe(descriptors) != 0) return {};
    const pid_t child = fork();
    if (child < 0) {
        close(descriptors[0]);
        close(descriptors[1]);
        return {};
    }
    if (child == 0) {
        close(descriptors[0]);
        if (dup2(descriptors[1], STDOUT_FILENO) < 0) _exit(126);
        close(descriptors[1]);
        execlp("md5sum", "md5sum", "--", path.c_str(),
               static_cast<char*>(nullptr));
        _exit(127);
    }
    close(descriptors[1]);
    std::string line;
    std::array<char, 128> buffer{};
    ssize_t count = 0;
    while ((count = read(descriptors[0], buffer.data(), buffer.size())) > 0) {
        line.append(buffer.data(), static_cast<std::size_t>(count));
        if (line.size() > 256) break;
    }
    close(descriptors[0]);
    int status = 0;
    while (waitpid(child, &status, 0) < 0 && errno == EINTR) {}
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0 || line.size() < 32)
        return {};
    const std::string digest = line.substr(0, 32);
    if (!std::all_of(digest.begin(), digest.end(),
            [](unsigned char c) { return std::isxdigit(c) != 0; }))
        return {};
    std::string lower = digest;
    std::transform(lower.begin(), lower.end(), lower.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return lower;
}

bool GameAssistanceStore::parseCheatFile(
    const std::filesystem::path& path,
    std::vector<CheatOption>& cheats) {
    std::ifstream input(path);
    if (!input) return false;
    std::map<std::size_t, std::pair<std::string, std::string>> parsed;
    std::string line;
    std::size_t count = 0;
    while (std::getline(input, line)) {
        const auto equal = line.find('=');
        if (equal == std::string::npos) continue;
        const std::string key = trim(line.substr(0, equal));
        const std::string value = trim(line.substr(equal + 1));
        if (key == "cheats") {
            try { count = static_cast<std::size_t>(std::stoul(value)); }
            catch (...) { return false; }
            continue;
        }
        if (key.rfind("cheat", 0) != 0) continue;
        const auto suffix = key.find('_', 5);
        if (suffix == std::string::npos) continue;
        std::size_t index = 0;
        try { index = static_cast<std::size_t>(std::stoul(key.substr(5, suffix - 5))); }
        catch (...) { continue; }
        if (index >= 10000) return false;
        auto& fields = parsed[index];
        const std::string kind = key.substr(suffix + 1);
        if (kind == "desc") fields.first = quotedValue(value);
        else if (kind == "code") fields.second = quotedValue(value);
    }
    if (!input.eof() || count == 0 || count > 10000) return false;
    std::vector<CheatOption> result;
    result.reserve(count);
    for (std::size_t index = 0; index < count; ++index) {
        const auto found = parsed.find(index);
        if (found == parsed.end() || found->second.first.empty() ||
            found->second.second.empty())
            continue;
        CheatOption cheat;
        cheat.description = found->second.first;
        cheat.code = found->second.second;
        cheat.id = hashText(stableHash(cheat.description + "\n" + cheat.code));
        cheat.recommended = isRecommended(cheat.description);
        result.push_back(std::move(cheat));
    }
    if (result.empty()) return false;
    cheats = std::move(result);
    return true;
}

std::string GameAssistanceStore::identity(
    const std::filesystem::path& rom) const {
    std::filesystem::path relative;
    if (!pathRelativeTo(romRoot_, rom, relative)) return {};
    return hashText(stableHash(relative.generic_string()));
}

std::filesystem::path GameAssistanceStore::selectionsPath(
    const std::string& id) const {
    return configRoot_ / "games" / (id + ".conf");
}

std::filesystem::path GameAssistanceStore::gameEnabledPath(
    const std::string& id) const {
    return configRoot_ / "games" / (id + ".enabled");
}

bool GameAssistanceStore::loadGameEnabled(
    const std::filesystem::path& rom, bool& enabled) const {
    const auto id = identity(rom);
    if (id.empty()) return false;
    const auto path = gameEnabledPath(id);
    std::ifstream input(path);
    if (!input) {
        std::error_code error;
        if (std::filesystem::exists(path, error) || error) return false;
        // Existing per-game cheat selections predate the game-level switch.
        // Default On to retain their previous effective behavior.
        enabled = true;
        return true;
    }
    std::string header, value, extra;
    if (!std::getline(input, header) ||
        header != "KIDDOS_GAME_ASSISTANCE_ENABLED_V1" ||
        !std::getline(input, value) || (value != "ON" && value != "OFF") ||
        std::getline(input, extra) || !input.eof())
        return false;
    enabled = value == "ON";
    return true;
}

bool GameAssistanceStore::gameForRom(
    const std::filesystem::path& rom, AssistanceGame& game) const {
    const std::string digest = md5File(rom);
    if (digest.empty()) return false;
    const CheatCatalogEntry* selected = nullptr;
    for (const auto& entry : catalog_)
        if (digest == entry.md5) { selected = &entry; break; }
    if (!selected) return false;
    AssistanceGame result;
    result.title = selected->title;
    result.platform = selected->platform;
    result.md5 = selected->md5;
    result.coreLibrary = selected->coreLibrary;
    if (!parseCheatFile(cheatDataRoot_ / selected->cheatFile, result.cheats))
        return false;
    if (!loadGameEnabled(rom, result.enabled)) return false;
    std::vector<std::string> enabled;
    if (!loadSelections(rom, enabled)) return false;
    const std::set<std::string> enabledSet(enabled.begin(), enabled.end());
    for (auto& cheat : result.cheats)
        cheat.enabled = enabledSet.count(cheat.id) > 0;
    game = std::move(result);
    return true;
}

std::vector<CheatOption> GameAssistanceStore::cheatsForRom(
    const std::filesystem::path& rom, AssistanceFilter filter) const {
    AssistanceGame game;
    if (!gameForRom(rom, game)) return {};
    std::vector<CheatOption> filtered;
    for (const auto& cheat : game.cheats) {
        if (filter == AssistanceFilter::Recommended && !cheat.recommended)
            continue;
        if (filter == AssistanceFilter::Enabled && !cheat.enabled)
            continue;
        filtered.push_back(cheat);
    }
    std::stable_sort(filtered.begin(), filtered.end(),
        [](const CheatOption& left, const CheatOption& right) {
            return left.recommended && !right.recommended;
        });
    return filtered;
}

bool GameAssistanceStore::loadSelections(
    const std::filesystem::path& rom, std::vector<std::string>& ids) const {
    ids.clear();
    const auto id = identity(rom);
    if (id.empty()) return false;
    std::ifstream input(selectionsPath(id));
    if (!input) {
        std::error_code error;
        return !std::filesystem::exists(selectionsPath(id), error) && !error;
    }
    std::string line;
    if (!std::getline(input, line) || line != "KIDDOS_GAME_ASSISTANCE_V1")
        return false;
    while (std::getline(input, line)) {
        if (line.rfind("cheat=", 0) != 0) return false;
        const std::string value = line.substr(6);
        if (value.empty() || value.size() > 32) return false;
        ids.push_back(value);
    }
    return input.eof();
}

bool GameAssistanceStore::saveSelections(
    const std::filesystem::path& rom,
    const std::vector<std::string>& ids) const {
    const auto id = identity(rom);
    if (id.empty()) return false;
    std::ostringstream content;
    content << "KIDDOS_GAME_ASSISTANCE_V1\n";
    for (const auto& cheat : ids) content << "cheat=" << cheat << '\n';
    return writeAtomic(selectionsPath(id), content.str());
}

bool GameAssistanceStore::setCheatEnabled(
    const std::filesystem::path& rom,
    const std::string& cheatId, bool enabled) const {
    AssistanceGame game;
    if (!gameForRom(rom, game)) return false;
    if (std::none_of(game.cheats.begin(), game.cheats.end(),
            [&](const CheatOption& cheat) { return cheat.id == cheatId; }))
        return false;
    std::vector<std::string> ids;
    if (!loadSelections(rom, ids)) return false;
    const auto found = std::find(ids.begin(), ids.end(), cheatId);
    if (enabled && found == ids.end()) ids.push_back(cheatId);
    if (!enabled && found != ids.end()) ids.erase(found);
    return saveSelections(rom, ids);
}

bool GameAssistanceStore::toggleCheat(
    const std::filesystem::path& rom,
    const std::string& cheatId) const {
    AssistanceGame game;
    if (!gameForRom(rom, game)) return false;
    const auto found = std::find_if(game.cheats.begin(), game.cheats.end(),
        [&](const CheatOption& cheat) { return cheat.id == cheatId; });
    return found != game.cheats.end() &&
           setCheatEnabled(rom, cheatId, !found->enabled);
}

AssistanceLaunch GameAssistanceStore::prepareLaunch(
    const std::filesystem::path& rom,
    const std::filesystem::path& core) const {
    AssistanceLaunch launch;
    AssistanceGame game;
    if (!gameForRom(rom, game))
        return launch;
    const auto entry = std::find_if(catalog_.begin(), catalog_.end(),
        [&](const CheatCatalogEntry& candidate) {
            return candidate.md5 == game.md5;
        });
    if (entry == catalog_.end() ||
        core.filename().string() != entry->coreFile)
        return launch;
    const std::string id = identity(rom);
    if (id.empty()) return launch;

    launch.databasePath = configRoot_ / "autoload" / id;
    const auto coreDirectory = launch.databasePath / game.coreLibrary;
    const auto autoFile = coreDirectory / (rom.stem().string() + ".cht");
    std::error_code error;
    std::filesystem::create_directories(coreDirectory, error);
    if (error) return {};

    std::ostringstream text;
    text << "cheats = " << game.cheats.size() << "\n\n";
    const bool easyModeEnabled = easyMode();
    const bool gameEnabled = game.enabled;
    const bool assistanceEnabled = easyModeEnabled && gameEnabled;
    bool selected = false;
    for (std::size_t index = 0; index < game.cheats.size(); ++index) {
        const auto& cheat = game.cheats[index];
        text << "cheat" << index << "_desc = \""
             << escapeConfig(cheat.description) << "\"\n"
             << "cheat" << index << "_code = \""
             << escapeConfig(cheat.code) << "\"\n"
             << "cheat" << index << "_enable = "
             << (cheat.enabled && assistanceEnabled ? "true" : "false")
             << "\n\n";
        selected = selected || cheat.enabled;
    }
    if (!writeAtomic(autoFile, text.str())) return {};
    launch.compatible = true;
    launch.applyAfterLoad = assistanceEnabled && selected;
    return launch;
}

} // namespace KiddosGames
