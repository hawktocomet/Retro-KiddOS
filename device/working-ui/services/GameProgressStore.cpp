// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "GameProgressStore.hpp"
#include "GameProgressTrace.hpp"

#include <array>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <system_error>
#include <map>
#include <cstdint>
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
    // RetroArch's auto state suffix is appended to the complete state path:
    // --savestate /path/game.state produces /path/game.state.auto.
    return std::filesystem::path(statePath.string() + ".auto");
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

ProgressStore::ProgressStore(std::filesystem::path configRoot,
                             std::filesystem::path romRoot)
    : configRoot_(std::move(configRoot)), romRoot_(std::move(romRoot)) {}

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
    launch.statePath = statePathFor(rom);
    if (launch.statePath.empty()) {
        launch.preserveExistingState = true;
        if (ProgressTrace::enabled()) {
            std::fprintf(stderr,
                "KiddOS progress trace: prepare rom=\"%s\" mode=%s "
                "state=unmanaged preserve=1\n",
                rom.c_str(), modeName(launch.mode));
        }
        return launch;
    }
    if (launch.mode == ProgressMode::FreshStart) {
        if (ProgressTrace::enabled()) {
            std::fprintf(stderr,
                "KiddOS progress trace: prepare rom=\"%s\" id=%s "
                "mode=%s base_state=\"%s\" auto_state=\"%s\" "
                "metadata=\"%s\" auto_load=0 auto_save=0 preserve=0 "
                "auto_file={%s} metadata_file={%s}\n",
                rom.c_str(), launch.statePath.stem().c_str(),
                modeName(launch.mode), launch.statePath.c_str(),
                automaticStatePath(launch.statePath).c_str(),
                metadataPath(launch.statePath.stem().string()).c_str(),
                fileState(automaticStatePath(launch.statePath)).c_str(),
                fileState(metadataPath(launch.statePath.stem().string())).c_str());
        }
        return launch;
    }

    const std::string id = identity(rom);
    const auto autoState = automaticStatePath(launch.statePath);
    std::error_code error;
    const bool stateExists =
        std::filesystem::exists(autoState, error) && !error;
    const bool metadataValid = stateExists &&
        metadataMatches(id, rom, core, autoState);
    if (stateExists && !metadataValid) {
        launch.preserveExistingState = true;
        if (ProgressTrace::enabled()) {
            std::fprintf(stderr,
                "KiddOS progress trace: prepare rom=\"%s\" id=%s "
                "core=\"%s\" mode=%s base_state=\"%s\" "
                "auto_state=\"%s\" metadata=\"%s\" "
                "auto_exists=1 metadata_valid=0 auto_load=0 auto_save=0 "
                "preserve=1 auto_file={%s} metadata_file={%s}\n",
                rom.c_str(), id.c_str(), core.c_str(), modeName(launch.mode),
                launch.statePath.c_str(), autoState.c_str(),
                metadataPath(id).c_str(), fileState(autoState).c_str(),
                fileState(metadataPath(id)).c_str());
        }
        return launch;
    }

    launch.autoLoad = true;
    launch.autoSave = true;
    if (ProgressTrace::enabled()) {
        std::fprintf(stderr,
            "KiddOS progress trace: prepare rom=\"%s\" id=%s "
            "core=\"%s\" mode=%s base_state=\"%s\" "
            "auto_state=\"%s\" metadata=\"%s\" auto_exists=%d "
            "metadata_valid=%d auto_load=1 auto_save=1 preserve=0 "
            "auto_file={%s} metadata_file={%s}\n",
            rom.c_str(), id.c_str(), core.c_str(), modeName(launch.mode),
            launch.statePath.c_str(), autoState.c_str(),
            metadataPath(id).c_str(), stateExists ? 1 : 0,
            metadataValid ? 1 : 0, fileState(autoState).c_str(),
            fileState(metadataPath(id)).c_str());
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

bool ProgressStore::resetAutomaticResumePoint(
    const std::filesystem::path& rom) const {
    const auto id = identity(rom);
    if (id.empty()) return false;
    const auto automaticState = automaticStatePath(statePathFor(rom));
    const auto metadata = metadataPath(id);
    if (ProgressTrace::enabled()) {
        std::fprintf(stderr,
            "KiddOS progress trace: reset begin rom=\"%s\" id=%s "
            "auto_state=\"%s\" metadata=\"%s\" "
            "auto_before={%s} metadata_before={%s}\n",
            rom.c_str(), id.c_str(), automaticState.c_str(),
            metadata.c_str(), fileState(automaticState).c_str(),
            fileState(metadata).c_str());
    }
    std::error_code error;
    std::filesystem::create_directories(configRoot_, error);
    if (error) {
        if (ProgressTrace::enabled()) {
            std::fprintf(stderr,
                "KiddOS progress trace: reset mkdir path=\"%s\" "
                "error=%s\n",
                configRoot_.c_str(), error.message().c_str());
        }
        return false;
    }
    bool success = true;
    bool stateRemoved = false;
    bool metadataRemoved = false;
    for (const auto& path : {automaticState, metadata}) {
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
        if (removed && path == automaticState) stateRemoved = true;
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
    if (ProgressTrace::enabled()) {
        std::fprintf(stderr,
            "KiddOS progress trace: reset end rom=\"%s\" id=%s "
            "auto_removed=%d metadata_removed=%d result=%s "
            "auto_after={%s} metadata_after={%s}\n",
            rom.c_str(), id.c_str(), stateRemoved ? 1 : 0,
            metadataRemoved ? 1 : 0, success ? "success" : "failure",
            fileState(automaticState).c_str(), fileState(metadata).c_str());
    }
    return success;
}

} // namespace KiddosGames
