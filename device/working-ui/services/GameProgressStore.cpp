// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "GameProgressStore.hpp"
#include "GameProgressTrace.hpp"

#include <array>
#include <cctype>
#include <cstdlib>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <system_error>
#include <map>
#include <cstdint>
#include <optional>
#include <utility>

namespace KiddosGames {
namespace {

std::uint64_t fnv1a(const std::string& value) {
    std::uint64_t hash = 14695981039346656037ULL;
    for (unsigned char byte : value) {
        hash ^= byte;
        hash *= 1099511628211ULL;
    }
    return hash;
}

std::string hex(std::uint64_t value) {
    std::ostringstream output;
    output << std::hex << std::setfill('0') << std::setw(16) << value;
    return output.str();
}

bool stamp(const std::filesystem::path& path,
           std::uintmax_t& size, std::int64_t& modified) {
    std::error_code error;
    if (!std::filesystem::is_regular_file(path, error) || error) return false;
    size = std::filesystem::file_size(path, error);
    if (error) return false;
    const auto time = std::filesystem::last_write_time(path, error);
    if (error) return false;
    modified = static_cast<std::int64_t>(time.time_since_epoch().count());
    return true;
}

std::filesystem::path automaticStatePath(
    const std::filesystem::path& statePath) {
    // RetroArch appends the automatic-state suffix to its effective base path.
    return std::filesystem::path(statePath.string() + ".auto");
}

std::string trim(std::string value) {
    const auto first = value.find_first_not_of(" \t\r");
    if (first == std::string::npos) return {};
    const auto last = value.find_last_not_of(" \t\r");
    return value.substr(first, last - first + 1);
}

std::optional<std::string> configValue(
    const std::filesystem::path& path, const std::string& wanted) {
    std::ifstream input(path);
    std::string line;
    while (std::getline(input, line)) {
        const auto equal = line.find('=');
        if (equal == std::string::npos || trim(line.substr(0, equal)) != wanted)
            continue;
        auto value = trim(line.substr(equal + 1));
        if (value.empty()) return std::string{};
        if (value.front() == '"') {
            const auto closing = value.find('"', 1);
            if (closing == std::string::npos) return std::nullopt;
            return value.substr(1, closing - 1);
        }
        const auto comment = value.find_first_of("#;");
        if (comment != std::string::npos)
            value = trim(value.substr(0, comment));
        return value;
    }
    return std::nullopt;
}

bool parseBoolean(const std::string& value, bool& result) {
    if (value == "true" || value == "1") {
        result = true;
        return true;
    }
    if (value == "false" || value == "0") {
        result = false;
        return true;
    }
    return false;
}

std::filesystem::path expandConfiguredPath(std::string value) {
    if (value.empty()) return {};
    if (value == "~" || value.rfind("~/", 0) == 0) {
        const char* home = std::getenv("HOME");
        if (!home || !*home) return {};
        value.replace(0, 1, home);
    }
    std::filesystem::path result(value);
    if (!result.is_absolute()) return {};
    return result.lexically_normal();
}

std::optional<std::string> infoValue(
    const std::filesystem::path& path, const std::string& wanted) {
    std::ifstream input(path);
    std::string line;
    while (std::getline(input, line)) {
        const auto equal = line.find('=');
        if (equal == std::string::npos || trim(line.substr(0, equal)) != wanted)
            continue;
        auto value = trim(line.substr(equal + 1));
        if (value.size() < 2 || value.front() != '"' || value.back() != '"')
            return std::nullopt;
        value = value.substr(1, value.size() - 2);
        if (value.empty() || value == "." || value == ".." ||
            value.find('/') != std::string::npos ||
            value.find('\\') != std::string::npos)
            return std::nullopt;
        return value;
    }
    return std::nullopt;
}

bool checksum(const std::filesystem::path& path, std::uint64_t& result) {
    std::ifstream input(path, std::ios::binary);
    if (!input) return false;
    std::uint64_t hash = 14695981039346656037ULL;
    std::array<char, 32 * 1024> buffer{};
    while (input) {
        input.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        const auto count = input.gcount();
        for (std::streamsize index = 0; index < count; ++index) {
            hash ^= static_cast<unsigned char>(buffer[static_cast<std::size_t>(index)]);
            hash *= 1099511628211ULL;
        }
    }
    if (!input.eof()) return false;
    result = hash;
    return true;
}

bool withinRoot(const std::filesystem::path& root,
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

std::map<std::string, std::string> readFields(
    const std::filesystem::path& path) {
    std::map<std::string, std::string> fields;
    std::ifstream input(path);
    std::string line;
    std::getline(input, line);
    if (line != "KIDDOS_GAME_STATE_V1") return fields;
    while (std::getline(input, line)) {
        const auto delimiter = line.find('=');
        if (delimiter == std::string::npos) return {};
        fields.emplace(line.substr(0, delimiter), line.substr(delimiter + 1));
    }
    return fields;
}

bool writeFields(const std::filesystem::path& path,
                 const std::map<std::string, std::string>& fields) {
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (error) return false;
    const auto temporary = path.string() + ".tmp";
    {
        std::ofstream output(temporary, std::ios::trunc);
        if (!output) return false;
        output << "KIDDOS_GAME_STATE_V1\n";
        for (const auto& field : fields)
            output << field.first << '=' << field.second << '\n';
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

std::string asString(std::uint64_t value) {
    return std::to_string(value);
}

const char* modeName(ProgressMode mode) {
    return mode == ProgressMode::FreshStart ? "fresh-start" : "resume";
}

std::string fileState(const std::filesystem::path& path) {
    std::error_code error;
    const bool present = std::filesystem::exists(path, error);
    if (error) return "stat-error=" + error.message();
    if (!present) return "missing";

    const auto size = std::filesystem::file_size(path, error);
    if (error) return "size-error=" + error.message();
    const auto modified = std::filesystem::last_write_time(path, error);
    if (error) return "mtime-error=" + error.message();
    return "size=" + std::to_string(size) + " mtime_ticks=" +
           std::to_string(modified.time_since_epoch().count());
}

} // namespace

const char* progressIssueMessage(ProgressIssue issue) noexcept {
    switch (issue) {
    case ProgressIssue::None:
        return "no progress error";
    case ProgressIssue::RomOutsideManagedRoot:
        return "the ROM path could not be verified inside the managed ROM root";
    case ProgressIssue::RomNameUnavailable:
        return "the ROM filename is unavailable for automatic save-state naming";
    case ProgressIssue::CoreUnavailable:
        return "the selected core is unavailable for automatic save-state naming";
    case ProgressIssue::SavestateDirectoryUnavailable:
        return "RetroArch savestate_directory is missing or invalid";
    case ProgressIssue::CoreInformationUnavailable:
        return "core information is unavailable for sorted save states";
    }
    return "the automatic save-state path could not be resolved";
}

ProgressStore::ProgressStore(std::filesystem::path configRoot,
                             std::filesystem::path romRoot,
                             std::filesystem::path retroArchConfig,
                             std::filesystem::path coreInfoRoot)
    : configRoot_(std::move(configRoot)), romRoot_(std::move(romRoot)),
      retroArchConfig_(std::move(retroArchConfig)),
      coreInfoRoot_(std::move(coreInfoRoot)) {}

std::string ProgressStore::identity(
    const std::filesystem::path& rom) const {
    std::filesystem::path relative;
    if (!withinRoot(romRoot_, rom, relative)) return {};
    return hex(fnv1a(relative.generic_string()));
}

std::filesystem::path ProgressStore::settingsPath(
    const std::string& id) const {
    return configRoot_ / (id + ".conf");
}

std::filesystem::path ProgressStore::metadataPath(
    const std::string& id) const {
    return configRoot_ / (id + ".state.meta");
}

std::filesystem::path ProgressStore::statePathFor(
    const std::filesystem::path& rom) const {
    const auto id = identity(rom);
    return id.empty() ? std::filesystem::path{}
                      : configRoot_ / "states" / (id + ".state");
}

std::string ProgressStore::coreNameFor(
    const std::filesystem::path& core) const {
    auto infoName = core.filename();
    infoName.replace_extension(".info");
    const std::array<std::filesystem::path, 3> candidates = {
        core.parent_path() / infoName,
        coreInfoRoot_ / infoName,
        std::filesystem::path("/usr/share/libretro/info") / infoName
    };
    for (const auto& candidate : candidates) {
        const auto value = infoValue(candidate, "corename");
        if (value) return *value;
    }
    return {};
}

std::filesystem::path ProgressStore::savestateDirectoryFor(
    bool& sorted) const {
    const auto directory = configValue(retroArchConfig_, "savestate_directory");
    const auto sortOption = configValue(retroArchConfig_,
                                        "sort_savestates_enable");
    if (!directory || !sortOption || !parseBoolean(*sortOption, sorted))
        return {};
    return expandConfiguredPath(*directory);
}

std::filesystem::path ProgressStore::retroArchStatePathFor(
    const std::filesystem::path& rom,
    const std::filesystem::path& core) const {
    if (identity(rom).empty() || rom.stem().empty() || core.empty()) return {};
    bool sorted = false;
    const auto directory = savestateDirectoryFor(sorted);
    if (directory.empty()) return {};
    auto stateDirectory = directory;
    if (sorted) {
        const auto coreName = coreNameFor(core);
        if (coreName.empty()) return {};
        stateDirectory /= coreName;
    }
    return stateDirectory / (rom.stem().string() + ".state");
}

ProgressMode ProgressStore::modeFor(
    const std::filesystem::path& rom) const {
    const auto id = identity(rom);
    if (id.empty()) return ProgressMode::Resume;
    std::ifstream input(settingsPath(id));
    std::string header;
    std::string value;
    if (!std::getline(input, header) || header != "KIDDOS_PROGRESS_V1" ||
        !std::getline(input, value))
        return ProgressMode::Resume;
    return value == "FRESH_START" ? ProgressMode::FreshStart
                                   : ProgressMode::Resume;
}

bool ProgressStore::setMode(const std::filesystem::path& rom,
                            ProgressMode mode) const {
    const auto id = identity(rom);
    if (id.empty()) return false;
    std::error_code error;
    std::filesystem::create_directories(configRoot_, error);
    if (error) return false;
    const auto path = settingsPath(id);
    const auto temporary = path.string() + ".tmp";
    {
        std::ofstream output(temporary, std::ios::trunc);
        if (!output) return false;
        output << "KIDDOS_PROGRESS_V1\n"
               << (mode == ProgressMode::FreshStart
                       ? "FRESH_START\n" : "RESUME\n");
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

bool ProgressStore::metadataMatches(
    const std::string& id, const std::filesystem::path& rom,
    const std::filesystem::path& core,
    const std::filesystem::path& autoState) const {
    const auto fields = readFields(metadataPath(id));
    if (fields.size() != 10) return false;

    std::uintmax_t romSize = 0, coreSize = 0, stateSize = 0;
    std::int64_t romModified = 0, coreModified = 0, stateModified = 0;
    std::uint64_t romHash = 0, coreHash = 0, stateHash = 0;
    if (!stamp(rom, romSize, romModified) ||
        !stamp(core, coreSize, coreModified) ||
        !stamp(autoState, stateSize, stateModified) || stateSize < 1024 ||
        !checksum(rom, romHash) || !checksum(core, coreHash) ||
        !checksum(autoState, stateHash))
        return false;

    const auto field = [&](const char* key) -> std::string {
        const auto found = fields.find(key);
        return found == fields.end() ? std::string{} : found->second;
    };
    return field("rom") == id &&
           field("core") == hex(fnv1a(core.lexically_normal().string())) &&
           field("rom_hash") == hex(romHash) &&
           field("core_hash") == hex(coreHash) &&
           field("rom_size") == asString(romSize) &&
           field("rom_mtime") == std::to_string(romModified) &&
           field("core_size") == asString(coreSize) &&
           field("core_mtime") == std::to_string(coreModified) &&
           field("state_size") == asString(stateSize) &&
           field("state_hash") == hex(stateHash);
}

bool ProgressStore::writeMetadata(
    const std::string& id, const std::filesystem::path& rom,
    const std::filesystem::path& core,
    const std::filesystem::path& autoState) const {
    std::uintmax_t romSize = 0, coreSize = 0, stateSize = 0;
    std::int64_t romModified = 0, coreModified = 0, stateModified = 0;
    std::uint64_t romHash = 0, coreHash = 0, stateHash = 0;
    if (!stamp(rom, romSize, romModified) ||
        !stamp(core, coreSize, coreModified) ||
        !stamp(autoState, stateSize, stateModified) || stateSize < 1024 ||
        !checksum(rom, romHash) || !checksum(core, coreHash) ||
        !checksum(autoState, stateHash))
        return false;

    return writeFields(metadataPath(id), {
        {"rom", id},
        {"core", hex(fnv1a(core.lexically_normal().string()))},
        {"rom_hash", hex(romHash)},
        {"core_hash", hex(coreHash)},
        {"rom_size", asString(romSize)},
        {"rom_mtime", std::to_string(romModified)},
        {"core_size", asString(coreSize)},
        {"core_mtime", std::to_string(coreModified)},
        {"state_size", asString(stateSize)},
        {"state_hash", hex(stateHash)}
    });
}

ProgressLaunch ProgressStore::prepare(
    const std::filesystem::path& rom,
    const std::filesystem::path& core) const {
    ProgressLaunch launch;
    launch.mode = modeFor(rom);
    const std::string id = identity(rom);
    if (id.empty()) {
        launch.issue = ProgressIssue::RomOutsideManagedRoot;
        launch.preserveExistingState = true;
        return launch;
    }
    if (rom.stem().empty()) {
        launch.issue = ProgressIssue::RomNameUnavailable;
        launch.preserveExistingState = true;
        return launch;
    }
    if (core.empty()) {
        launch.issue = ProgressIssue::CoreUnavailable;
        launch.preserveExistingState = true;
        return launch;
    }
    launch.savestateDirectory = savestateDirectoryFor(launch.sortSavestates);
    if (launch.savestateDirectory.empty()) {
        launch.issue = ProgressIssue::SavestateDirectoryUnavailable;
        launch.preserveExistingState = true;
        if (ProgressTrace::enabled()) {
            std::fprintf(stderr,
                "KiddOS progress trace: prepare rom=\"%s\" core=\"%s\" "
                "mode=%s issue=%s config=\"%s\" preserve=1\n",
                rom.c_str(), core.c_str(), modeName(launch.mode),
                progressIssueMessage(launch.issue), retroArchConfig_.c_str());
        }
        return launch;
    }
    auto stateDirectory = launch.savestateDirectory;
    if (launch.sortSavestates) {
        const auto coreName = coreNameFor(core);
        if (coreName.empty()) {
            launch.issue = ProgressIssue::CoreInformationUnavailable;
            launch.preserveExistingState = true;
            return launch;
        }
        stateDirectory /= coreName;
    }
    launch.statePath = stateDirectory / (rom.stem().string() + ".state");
    const auto autoState = automaticStatePath(launch.statePath);
    const auto metadata = metadataPath(id);
    if (launch.mode == ProgressMode::FreshStart) {
        if (ProgressTrace::enabled()) {
            std::fprintf(stderr,
                "KiddOS progress trace: prepare rom=\"%s\" id=%s core=\"%s\" "
                "mode=%s base_state=\"%s\" auto_state=\"%s\" "
                "savestate_directory=\"%s\" sort=%d metadata=\"%s\" "
                "auto_load=0 auto_save=0 preserve=0 "
                "auto_file={%s} metadata_file={%s}\n",
                rom.c_str(), id.c_str(), core.c_str(), modeName(launch.mode),
                launch.statePath.c_str(), autoState.c_str(),
                launch.savestateDirectory.c_str(),
                launch.sortSavestates ? 1 : 0, metadata.c_str(),
                fileState(autoState).c_str(), fileState(metadata).c_str());
        }
        return launch;
    }

    std::error_code error;
    const bool stateExists =
        std::filesystem::exists(autoState, error) && !error;
    if (error) {
        launch.preserveExistingState = true;
        if (ProgressTrace::enabled()) {
            std::fprintf(stderr,
                "KiddOS progress trace: prepare rom=\"%s\" id=%s "
                "auto_state=\"%s\" inspect_error=%s auto_load=0 "
                "auto_save=0 preserve=1\n",
                rom.c_str(), id.c_str(), autoState.c_str(),
                error.message().c_str());
        }
        return launch;
    }

    const bool metadataExists = std::filesystem::exists(metadata, error);
    if (error) {
        launch.preserveExistingState = true;
        return launch;
    }
    const bool metadataValid = stateExists && metadataExists &&
        metadataMatches(id, rom, core, autoState);
    if (stateExists && metadataExists && !metadataValid) {
        launch.preserveExistingState = true;
        if (ProgressTrace::enabled()) {
            std::fprintf(stderr,
                "KiddOS progress trace: prepare rom=\"%s\" id=%s "
                "core=\"%s\" mode=%s base_state=\"%s\" "
                "auto_state=\"%s\" metadata=\"%s\" "
                "auto_exists=1 metadata_exists=1 metadata_valid=0 "
                "auto_load=0 auto_save=0 preserve=1 "
                "auto_file={%s} metadata_file={%s}\n",
                rom.c_str(), id.c_str(), core.c_str(), modeName(launch.mode),
                launch.statePath.c_str(), autoState.c_str(), metadata.c_str(),
                fileState(autoState).c_str(), fileState(metadata).c_str());
        }
        return launch;
    }

    launch.autoLoad = true;
    // A checkpoint created before KiddOS's integrity manifest is a legacy
    // owner save. Keep it resumable, but never overwrite it automatically.
    // Resetting it starts managed autosave again with a fresh checkpoint.
    launch.autoSave = !stateExists || metadataValid;
    launch.preserveExistingState = stateExists && !metadataExists;
    if (ProgressTrace::enabled()) {
        std::fprintf(stderr,
            "KiddOS progress trace: prepare rom=\"%s\" id=%s "
            "core=\"%s\" mode=%s base_state=\"%s\" "
            "auto_state=\"%s\" savestate_directory=\"%s\" sort=%d "
            "metadata=\"%s\" auto_exists=%d metadata_exists=%d "
            "metadata_valid=%d auto_load=1 auto_save=%d preserve=%d "
            "auto_file={%s} metadata_file={%s}\n",
            rom.c_str(), id.c_str(), core.c_str(), modeName(launch.mode),
            launch.statePath.c_str(), autoState.c_str(),
            launch.savestateDirectory.c_str(),
            launch.sortSavestates ? 1 : 0, metadata.c_str(),
            stateExists ? 1 : 0, metadataExists ? 1 : 0,
            metadataValid ? 1 : 0, launch.autoSave ? 1 : 0,
            launch.preserveExistingState ? 1 : 0,
            fileState(autoState).c_str(), fileState(metadata).c_str());
    }
    return launch;
}

bool ProgressStore::recordSuccessfulExit(
    const std::filesystem::path& rom,
    const std::filesystem::path& core,
    const ProgressLaunch& launch) const {
    if (launch.mode != ProgressMode::Resume || !launch.autoSave ||
        launch.preserveExistingState || launch.statePath.empty()) {
        if (ProgressTrace::enabled()) {
            std::fprintf(stderr,
                "KiddOS progress trace: exit-save skipped rom=\"%s\" "
                "mode=%s auto_save=%d preserve=%d base_state=\"%s\"\n",
                rom.c_str(), modeName(launch.mode), launch.autoSave ? 1 : 0,
                launch.preserveExistingState ? 1 : 0,
                launch.statePath.c_str());
        }
        return false;
    }
    const auto id = identity(rom);
    if (id.empty()) return false;
    const auto autoState = automaticStatePath(launch.statePath);
    const bool success = writeMetadata(id, rom, core, autoState);
    if (ProgressTrace::enabled()) {
        std::fprintf(stderr,
            "KiddOS progress trace: exit-save rom=\"%s\" id=%s "
            "core=\"%s\" auto_state=\"%s\" metadata=\"%s\" "
            "metadata_written=%d auto_file={%s} metadata_file={%s}\n",
            rom.c_str(), id.c_str(), core.c_str(), autoState.c_str(),
            metadataPath(id).c_str(), success ? 1 : 0,
            fileState(autoState).c_str(), fileState(metadataPath(id)).c_str());
    }
    return success;
}

ResetResumePointResult ProgressStore::resetAutomaticResumePoint(
    const std::filesystem::path& rom,
    const std::filesystem::path& core) const {
    const auto id = identity(rom);
    if (id.empty() || core.empty()) return ResetResumePointResult::Failed;
    const auto baseState = retroArchStatePathFor(rom, core);
    if (baseState.empty()) return ResetResumePointResult::Failed;
    const auto automaticState = automaticStatePath(baseState);
    const auto legacyAutomaticState =
        automaticStatePath(statePathFor(rom));
    const auto metadata = metadataPath(id);
    if (ProgressTrace::enabled()) {
        std::fprintf(stderr,
            "KiddOS progress trace: reset begin rom=\"%s\" id=%s core=\"%s\" "
            "auto_state=\"%s\" legacy_auto_state=\"%s\" "
            "metadata=\"%s\" auto_before={%s} legacy_auto_before={%s} "
            "metadata_before={%s}\n",
            rom.c_str(), id.c_str(), core.c_str(), automaticState.c_str(),
            legacyAutomaticState.c_str(), metadata.c_str(),
            fileState(automaticState).c_str(),
            fileState(legacyAutomaticState).c_str(),
            fileState(metadata).c_str());
    }
    std::error_code error;
    bool success = true;
    bool stateRemoved = false;
    bool metadataRemoved = false;
    for (const auto& path :
         {automaticState, legacyAutomaticState, metadata}) {
        error.clear();
        const bool present = std::filesystem::exists(path, error);
        if (error) {
            success = false;
            if (ProgressTrace::enabled()) {
                std::fprintf(stderr,
                    "KiddOS progress trace: reset inspect path=\"%s\" "
                    "error=%s\n",
                    path.c_str(), error.message().c_str());
            }
            continue;
        }
        if (!present) {
            if (ProgressTrace::enabled()) {
                std::fprintf(stderr,
                    "KiddOS progress trace: reset remove path=\"%s\" "
                    "attempted=0 reason=absent\n",
                    path.c_str());
            }
            continue;
        }

        const bool removed = std::filesystem::remove(path, error);
        if (error || !removed) success = false;
        if (removed && (path == automaticState ||
                        path == legacyAutomaticState))
            stateRemoved = true;
        if (removed && path == metadata) metadataRemoved = true;
        if (ProgressTrace::enabled()) {
            std::fprintf(stderr,
                "KiddOS progress trace: reset remove path=\"%s\" "
                "attempted=1 removed=%d error=%s after={%s}\n",
                path.c_str(), removed ? 1 : 0,
                error ? error.message().c_str() : "none",
                fileState(path).c_str());
        }
    }
    const auto result = !success
        ? ResetResumePointResult::Failed
        : stateRemoved ? ResetResumePointResult::Removed
                       : ResetResumePointResult::AlreadyClear;
    if (ProgressTrace::enabled()) {
        std::fprintf(stderr,
            "KiddOS progress trace: reset end rom=\"%s\" id=%s "
            "auto_removed=%d metadata_removed=%d result=%s "
            "auto_after={%s} metadata_after={%s}\n",
            rom.c_str(), id.c_str(), stateRemoved ? 1 : 0,
            metadataRemoved ? 1 : 0,
            result == ResetResumePointResult::Removed ? "removed" :
                result == ResetResumePointResult::AlreadyClear
                    ? "already-clear" : "failure",
            fileState(automaticState).c_str(), fileState(metadata).c_str());
    }
    return result;
}

} // namespace KiddosGames
