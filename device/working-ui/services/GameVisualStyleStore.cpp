// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "GameVisualStyleStore.hpp"

#include <algorithm>
#include <cerrno>
#include <fstream>
#include <iomanip>
#include <set>
#include <sstream>
#include <vector>
#include <sys/file.h>
#include <fcntl.h>
#include <unistd.h>

namespace KiddosGames {
namespace {
const std::vector<std::string> kSystemGroups = {
    "gb", "gbc", "gba", "nes", "snes", "genesis", "ngp", "ngpc",
    "arcade"
};

bool validReference(const std::string& value) {
    const std::filesystem::path path(value);
    if (value.empty() || path.is_absolute()) return false;
    for (const auto& part : path)
        if (part == "." || part == "..") return false;
    return path.generic_string() == value;
}

const char* name(VisualStyle style) {
    return style == VisualStyle::Original ? "original" : "default";
}

bool parseStyle(const std::string& value, VisualStyle& style) {
    if (value == "default") style = VisualStyle::UseSystemDefault;
    else if (value == "original") style = VisualStyle::Original;
    else return false;
    return true;
}
}

bool GameVisualStyleStore::load(
    std::map<std::string, VisualStyle>& games) const {
    const std::string lockPath = path_.string() + ".lock";
    const int lock = open(lockPath.c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0600);
    if (lock < 0 || flock(lock, LOCK_SH) != 0) {
        if (lock >= 0) close(lock);
        return false;
    }
    std::ifstream input(path_);
    std::string magic;
    bool ok = static_cast<bool>(std::getline(input, magic)) &&
              magic == "KIDDOS_GAME_VISUAL_STYLES_V1";
    std::set<std::string> systems;
    std::map<std::string, VisualStyle> loaded;
    std::string kind;
    while (ok && input >> kind) {
        if (kind == "system") {
            std::string group, style;
            if (!(input >> std::quoted(group) >> std::quoted(style)) ||
                std::find(kSystemGroups.begin(), kSystemGroups.end(), group) ==
                    kSystemGroups.end() || style != "original" ||
                !systems.insert(group).second)
                ok = false;
        } else if (kind == "game") {
            std::string reference, styleName;
            VisualStyle style{};
            if (!(input >> std::quoted(reference) >> std::quoted(styleName)) ||
                !validReference(reference) || !parseStyle(styleName, style) ||
                !loaded.emplace(reference, style).second)
                ok = false;
        } else {
            ok = false;
        }
    }
    ok = ok && input.eof() && systems.size() == kSystemGroups.size();
    (void)flock(lock, LOCK_UN);
    close(lock);
    if (ok) games = std::move(loaded);
    return ok;
}

bool GameVisualStyleStore::save(
    const std::map<std::string, VisualStyle>& games) const {
    std::error_code error;
    std::filesystem::create_directories(path_.parent_path(), error);
    if (error) return false;
    const std::string lockPath = path_.string() + ".lock";
    const int lock = open(lockPath.c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0600);
    if (lock < 0 || flock(lock, LOCK_EX) != 0) {
        if (lock >= 0) close(lock);
        return false;
    }
    const std::string temporary = path_.string() + ".tmp." +
                                  std::to_string(getpid());
    const int fd = open(temporary.c_str(), O_CREAT | O_EXCL | O_WRONLY |
                        O_CLOEXEC, 0600);
    if (fd < 0) {
        (void)flock(lock, LOCK_UN); close(lock); return false;
    }
    std::string contents = "KIDDOS_GAME_VISUAL_STYLES_V1\n";
    for (const auto& group : kSystemGroups) {
        std::ostringstream line;
        line << "system " << std::quoted(group) << " \"original\"\n";
        contents += line.str();
    }
    for (const auto& [reference, style] : games) {
        if (!validReference(reference) ||
            (style != VisualStyle::UseSystemDefault &&
             style != VisualStyle::Original)) {
            close(fd); (void)unlink(temporary.c_str());
            (void)flock(lock, LOCK_UN); close(lock); return false;
        }
        std::ostringstream line;
        line << "game " << std::quoted(reference) << ' '
             << std::quoted(name(style)) << '\n';
        contents += line.str();
    }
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
    if (ok && rename(temporary.c_str(), path_.c_str()) != 0) ok = false;
    if (!ok) (void)unlink(temporary.c_str());
    (void)flock(lock, LOCK_UN);
    close(lock);
    return ok;
}

bool GameVisualStyleStore::overrideForGame(
    const std::string& relativePath, VisualStyle& style) const {
    if (!validReference(relativePath)) return false;
    std::error_code error;
    if (!std::filesystem::exists(path_, error)) {
        if (error) return false;
        style = VisualStyle::UseSystemDefault;
        return true;
    }
    std::map<std::string, VisualStyle> games;
    if (!load(games)) return false;
    const auto found = games.find(relativePath);
    style = found == games.end()
        ? VisualStyle::UseSystemDefault : found->second;
    return true;
}

bool GameVisualStyleStore::setOverrideForGame(
    const std::string& relativePath, VisualStyle style) const {
    if (!validReference(relativePath) ||
        (style != VisualStyle::UseSystemDefault &&
         style != VisualStyle::Original))
        return false;
    std::map<std::string, VisualStyle> games;
    std::error_code error;
    if (std::filesystem::exists(path_, error)) {
        if (error || !load(games)) return false;
    } else if (error) {
        return false;
    }
    if (style == VisualStyle::UseSystemDefault) games.erase(relativePath);
    else games[relativePath] = style;
    return save(games);
}

VisualStyle GameVisualStyleStore::systemDefaultFor(
    const std::string& platformGroup) {
    (void)platformGroup;
    return VisualStyle::Original;
}

} // namespace KiddosGames
