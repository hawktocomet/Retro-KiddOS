// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace KiddosGames {

enum class AssistanceFilter { Recommended, All, Enabled };

struct CheatOption {
    std::string id;
    std::string description;
    std::string code;
    bool recommended = false;
    bool enabled = false;
};

struct AssistanceGame {
    std::string title;
    std::string platform;
    std::string md5;
    std::string coreLibrary;
    bool enabled = true;
    std::vector<CheatOption> cheats;
};

struct CheatCatalogEntry {
    std::string title;
    std::string platform;
    std::string md5;
    std::string coreLibrary;
    std::string coreFile;
    std::filesystem::path cheatFile;
};

struct AssistanceLaunch {
    bool compatible = false;
    bool applyAfterLoad = false;
    std::filesystem::path databasePath;
};

class GameAssistanceStore {
public:
    explicit GameAssistanceStore(
        std::filesystem::path configRoot =
            "/storage/.config/kiddos/game-assistance",
        std::filesystem::path cheatDataRoot =
            "/storage/roms/.kiddos/cheat-data",
        std::filesystem::path romRoot = "/storage/roms");
    GameAssistanceStore(
        std::filesystem::path configRoot,
        std::filesystem::path cheatDataRoot,
        std::filesystem::path romRoot,
        std::vector<CheatCatalogEntry> catalog);

    bool easyMode() const;
    bool setEasyMode(bool enabled) const;
    bool toggleEasyMode() const;
    bool setGameEnabled(const std::filesystem::path& rom,
                        bool enabled) const;
    bool toggleGameEnabled(const std::filesystem::path& rom) const;

    bool gameForRom(const std::filesystem::path& rom,
                    AssistanceGame& game) const;
    std::vector<CheatOption> cheatsForRom(
        const std::filesystem::path& rom,
        AssistanceFilter filter = AssistanceFilter::All) const;
    bool setCheatEnabled(const std::filesystem::path& rom,
                         const std::string& cheatId, bool enabled) const;
    bool toggleCheat(const std::filesystem::path& rom,
                     const std::string& cheatId) const;
    AssistanceLaunch prepareLaunch(const std::filesystem::path& rom,
                                   const std::filesystem::path& core) const;

    static bool parseCheatFile(const std::filesystem::path& path,
                               std::vector<CheatOption>& cheats);
    static std::string md5File(const std::filesystem::path& path);

private:
    std::filesystem::path configRoot_;
    std::filesystem::path cheatDataRoot_;
    std::filesystem::path romRoot_;
    std::vector<CheatCatalogEntry> catalog_;

    std::string identity(const std::filesystem::path& rom) const;
    std::filesystem::path selectionsPath(const std::string& id) const;
    std::filesystem::path gameEnabledPath(const std::string& id) const;
    bool loadSelections(const std::filesystem::path& rom,
                        std::vector<std::string>& ids) const;
    bool saveSelections(const std::filesystem::path& rom,
                        const std::vector<std::string>& ids) const;
    bool loadGameEnabled(const std::filesystem::path& rom,
                         bool& enabled) const;
};

} // namespace KiddosGames
