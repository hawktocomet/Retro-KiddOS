// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "LibraryData.hpp"
#include "GamePlatform.hpp"

#include <algorithm>
#include <cstddef>
#include <cctype>
#include <fstream>
#include <initializer_list>
#include <iomanip>
#include <system_error>

namespace KiddosLibrary {
namespace {

std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

bool hidden(const fs::path& path) {
    for (const auto& part : path)
        if (!part.empty() && part.string().front() == '.') return true;
    return false;
}

bool inside(const fs::path& root, const fs::path& candidate,
            fs::path& resolved) {
    std::error_code ec;
    resolved = fs::canonical(candidate, ec);
    if (ec) return false;

    auto r = root.begin();
    auto p = resolved.begin();
    for (; r != root.end(); ++r, ++p)
        if (p == resolved.end() || *r != *p) return false;
    return true;
}

bool regularInside(const fs::path& root, const fs::path& path,
                   fs::path& resolved) {
    std::error_code ec;
    return fs::is_regular_file(path, ec) && !ec &&
           inside(root, path, resolved);
}

bool directoryInside(const fs::path& root, const fs::path& path,
                     fs::path& resolved) {
    std::error_code ec;
    return fs::is_directory(path, ec) && !ec &&
           inside(root, path, resolved);
}

bool hasExtension(const fs::path& path,
                  const std::vector<std::string>& extensions) {
    const std::string ext = lower(path.extension().string());
    return std::find(extensions.begin(), extensions.end(), ext) !=
           extensions.end();
}

fs::path findArtwork(const fs::path& dir,
                     const std::vector<std::string>& preferredNames) {
    std::error_code ec;
    std::vector<std::pair<std::string, fs::path>> entries;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end;
         it.increment(ec)) {
        if (it->is_regular_file(ec) && !ec)
            entries.emplace_back(lower(it->path().filename().string()),
                                 it->path());
        ec.clear();
    }

    for (const auto& preferred : preferredNames) {
        const std::string wanted = lower(preferred);
        for (const auto& entry : entries)
            if (entry.first == wanted) return entry.second;
    }
    return {};
}

fs::path artworkForMovie(const fs::path& file) {
    return findArtwork(file.parent_path(),
        {file.stem().string() + ".png", file.stem().string() + ".jpg"});
}

fs::path artworkForGame(const fs::path& file) {
    return findArtwork(file.parent_path(),
        {file.stem().string() + ".png",
         file.stem().string() + ".jpg",
         file.stem().string() + ".webp"});
}

fs::path artworkForShow(const fs::path& dir) {
    return findArtwork(dir,
        {"poster.jpg", "poster.png", "cover.jpg", "cover.png"});
}

bool validRelativeReference(const std::string& value) {
    if (value.empty()) return false;
    const fs::path path(value);
    if (path.is_absolute() || path.has_root_name() || path.has_root_directory())
        return false;
    for (const auto& part : path)
        if (part == ".." || part == "." || part.empty()) return false;
    return true;
}

bool naturalLess(const std::string& a, const std::string& b) {
    const std::string left = lower(a);
    const std::string right = lower(b);
    std::size_t i = 0;
    std::size_t j = 0;
    while (i < left.size() && j < right.size()) {
        const bool leftDigit = left[i] >= '0' && left[i] <= '9';
        const bool rightDigit = right[j] >= '0' && right[j] <= '9';
        if (leftDigit && rightDigit) {
            std::size_t leftEnd = i;
            std::size_t rightEnd = j;
            while (leftEnd < left.size() && left[leftEnd] >= '0' &&
                   left[leftEnd] <= '9') ++leftEnd;
            while (rightEnd < right.size() && right[rightEnd] >= '0' &&
                   right[rightEnd] <= '9') ++rightEnd;
            std::size_t leftNumber = i;
            std::size_t rightNumber = j;
            while (leftNumber < leftEnd && left[leftNumber] == '0') ++leftNumber;
            while (rightNumber < rightEnd && right[rightNumber] == '0') ++rightNumber;
            const std::size_t leftDigits = leftEnd - leftNumber;
            const std::size_t rightDigits = rightEnd - rightNumber;
            if (leftDigits != rightDigits) return leftDigits < rightDigits;
            const int order = left.compare(leftNumber, leftDigits,
                                           right, rightNumber, rightDigits);
            if (order != 0) return order < 0;
            const std::size_t leftRun = leftEnd - i;
            const std::size_t rightRun = rightEnd - j;
            if (leftRun != rightRun) return leftRun < rightRun;
            i = leftEnd;
            j = rightEnd;
            continue;
        }
        if (left[i] != right[j]) return left[i] < right[j];
        ++i;
        ++j;
    }
    if (left.size() != right.size()) return left.size() < right.size();
    return a < b;
}

std::string seasonNumber(const fs::path& path) {
    const std::string name = lower(path.filename().string());
    constexpr const char* prefix = "season ";
    if (name.compare(0, 7, prefix) != 0 || name.size() <= 7)
        return {};
    const std::string digits = name.substr(7);
    if (!std::all_of(digits.begin(), digits.end(),
            [](unsigned char c) { return c >= '0' && c <= '9'; }))
        return {};
    std::size_t first = digits.find_first_not_of('0');
    const std::string significant = first == std::string::npos
        ? "0" : digits.substr(first);
    if (significant.size() == 1) return "0" + significant;
    return significant;
}

bool hasExtension(const fs::path& path,
                  std::initializer_list<const char*> extensions) {
    const std::string ext = lower(path.extension().string());
    return std::any_of(extensions.begin(), extensions.end(),
        [&ext](const char* candidate) { return ext == candidate; });
}

std::vector<fs::path> recursiveFiles(const fs::path& root,
                                     const fs::path& dir,
                                     std::initializer_list<const char*> exts) {
    std::vector<fs::path> result;
    std::error_code ec;
    fs::recursive_directory_iterator it(
        dir, fs::directory_options::skip_permission_denied, ec), end;
    for (; !ec && it != end; it.increment(ec)) {
        if (hidden(it->path().lexically_relative(root))) {
            if (it->is_directory(ec)) it.disable_recursion_pending();
            ec.clear();
            continue;
        }
        fs::path resolved;
        if (regularInside(root, it->path(), resolved) &&
            hasExtension(resolved, exts))
            result.push_back(resolved);
        ec.clear();
    }
    std::sort(result.begin(), result.end(),
        [](const fs::path& a, const fs::path& b) {
            return lower(a.generic_string()) < lower(b.generic_string());
        });
    return result;
}


} // namespace

std::vector<Item> discover(const fs::path& rootPath, Category category,
                           const std::vector<fs::path>& coreRoots) {
    std::vector<Item> items;
    std::error_code ec;
    fs::path root = fs::canonical(rootPath, ec);
    if (ec || !fs::is_directory(root)) return items;

    if (category == Category::Games) {
        for (const auto& platform : KiddosGames::platforms()) {
            const std::string platformId = platform.platform;
            const auto core = coreRoots.empty()
                ? fs::path(platform.coreFiles.front())
                : KiddosGames::installedCore(coreRoots, platformId);
            if (core.empty()) continue;

            fs::path safeBase;
            if (!directoryInside(root, root / platform.directory, safeBase))
                continue;

            fs::directory_iterator it(safeBase, ec), end;
            for (; !ec && it != end; it.increment(ec)) {
                const fs::path path = it->path();
                if (hidden(path.filename()) ||
                    !KiddosGames::supportsExtension(
                        platform, lower(path.extension().string())))
                    continue;

                fs::path resolved;
                if (!regularInside(root, path, resolved))
                    continue;

                fs::path art = artworkForGame(path);
                fs::path safeArt;
                if (art.empty() || !regularInside(root, art, safeArt))
                    continue;

                Item item;
                item.title = path.stem().string();
                item.path = resolved.string();
                item.artwork = safeArt.string();
                item.platform = platformId;
                item.platformGroup = platform.group;
                item.requiredCore = core.filename().string();
                items.push_back(std::move(item));
            }
            ec.clear();
        }

        std::sort(items.begin(), items.end(),
            [](const Item& a, const Item& b) {
                return naturalLess(a.title, b.title);
            });
        return items;
    }

    const char* folder = nullptr;
    switch (category) {
        case Category::Movies: folder = "movies"; break;
        case Category::Music: folder = "music"; break;
        case Category::TVShows: folder = "tvshows"; break;
        case Category::Games: break;
    }

    fs::path base = root / folder;
    fs::path safeBase;
    if (!directoryInside(root, base, safeBase)) return items;

    if (category == Category::Movies) {
        const std::vector<std::string> exts =
            {".mp4", ".mkv", ".avi", ".mov", ".m4v"};
        fs::directory_iterator it(safeBase, ec), end;
        for (; !ec && it != end; it.increment(ec)) {
            const fs::path path = it->path();
            if (hidden(path.filename()) || !hasExtension(path, exts)) continue;
            fs::path resolved;
            if (!regularInside(root, path, resolved)) continue;
            fs::path art = artworkForMovie(path);
            fs::path safeArt;
            if (art.empty() || !regularInside(root, art, safeArt)) continue;
            items.push_back({path.stem().string(), resolved.string(),
                             safeArt.string(), {}, {}, {}, {}});
        }
    } else if (category == Category::Music) {
        fs::directory_iterator it(safeBase, ec), end;
        for (; !ec && it != end; it.increment(ec)) {
            const fs::path dir = it->path();
            if (hidden(dir.filename())) continue;
            fs::path safeDir;
            if (!directoryInside(root, dir, safeDir)) continue;

            Item item;
            item.title = dir.filename().string();
            item.path = safeDir.string();

            if (category == Category::Music) {
                fs::path art = findArtwork(dir, {"cover.jpg", "cover.png"});
                fs::path safeArt;
                if (art.empty() || !regularInside(root, art, safeArt)) continue;
                auto tracks = recursiveFiles(root, safeDir,
                    {".mp3", ".m4a", ".aac", ".flac", ".ogg",
                     ".opus", ".wav", ".wma"});
                if (tracks.empty()) continue;
                item.artwork = safeArt.string();
                for (const auto& track : tracks)
                    item.files.push_back(track.string());
            }
            items.push_back(std::move(item));
        }
    } else {
        fs::directory_iterator shows(safeBase, ec), showEnd;
        for (; !ec && shows != showEnd; shows.increment(ec)) {
            const fs::path showDir = shows->path();
            if (hidden(showDir.filename())) continue;
            fs::path safeShow;
            if (!directoryInside(root, showDir, safeShow)) continue;

            fs::path artwork = artworkForShow(safeShow);
            fs::path safeArtwork;
            if (artwork.empty() ||
                !regularInside(root, artwork, safeArtwork)) continue;

            bool foundSeason = false;
            std::error_code seasonError;
            fs::directory_iterator seasons(safeShow, seasonError), seasonEnd;
            for (; !seasonError && seasons != seasonEnd;
                 seasons.increment(seasonError)) {
                const fs::path seasonDir = seasons->path();
                if (hidden(seasonDir.filename())) continue;
                const std::string number = seasonNumber(seasonDir);
                if (number.empty()) continue;
                fs::path safeSeason;
                if (!directoryInside(root, seasonDir, safeSeason)) continue;

                auto episodes = recursiveFiles(root, safeSeason,
                    {".mp4", ".mkv", ".avi", ".mov", ".m4v", ".webm"});
                if (episodes.empty()) continue;

                Item item;
                item.title = safeShow.filename().string() + " Season " + number;
                item.path = safeSeason.string();
                item.artwork = safeArtwork.string();
                for (const auto& episode : episodes)
                    item.files.push_back(episode.string());
                items.push_back(std::move(item));
                foundSeason = true;
            }

            // Older SD cards placed a show's episodes directly in its folder.
            // Keep that content playable as one legacy season assignment.
            if (!foundSeason) {
                auto episodes = recursiveFiles(root, safeShow,
                    {".mp4", ".mkv", ".avi", ".mov", ".m4v", ".webm"});
                if (!episodes.empty()) {
                    Item item;
                    item.title = safeShow.filename().string();
                    item.path = safeShow.string();
                    item.artwork = safeArtwork.string();
                    for (const auto& episode : episodes)
                        item.files.push_back(episode.string());
                    items.push_back(std::move(item));
                }
            }
            ec.clear();
        }
    }

    std::sort(items.begin(), items.end(),
        [](const Item& a, const Item& b) {
            return naturalLess(a.title, b.title);
        });
    return items;
}

bool loadSlots(const fs::path& path, Slots& slots) {
    std::ifstream in(path);
    if (!in) return false;
    std::string magic;
    if (!std::getline(in, magic) || magic != "KIDDOS_SLOTS_V1") return false;

    Slots loaded{};
    for (auto& category : loaded) {
        for (auto& slot : category) {
            if (!(in >> std::quoted(slot))) return false;
            if (!slot.empty() && !validRelativeReference(slot)) return false;
        }
    }
    std::string extra;
    if (in >> extra) return false;
    slots = std::move(loaded);
    return true;
}

bool saveSlots(const fs::path& path, const Slots& slots) {
    for (const auto& category : slots)
        for (const auto& slot : category)
            if (!slot.empty() && !validRelativeReference(slot)) return false;

    std::error_code ec;
    if (!path.parent_path().empty())
        fs::create_directories(path.parent_path(), ec);
    if (ec) return false;

    fs::path temp = path;
    temp += ".tmp";
    {
        std::ofstream out(temp, std::ios::trunc);
        if (!out) return false;
        out << "KIDDOS_SLOTS_V1\n";
        for (const auto& category : slots)
            for (const auto& slot : category)
                out << std::quoted(slot) << '\n';
        if (!out) {
            out.close();
            fs::remove(temp, ec);
            return false;
        }
    }
    fs::rename(temp, path, ec);
    if (ec) {
        fs::remove(temp, ec);
        return false;
    }
    return true;
}

bool loadExperience(const fs::path& path, Experience& experience) {
    std::ifstream in(path);
    if (!in) return false;

    std::string magic;
    if (!std::getline(in, magic) ||
        (magic != "KIDDOS_EXPERIENCE_V1" &&
         magic != "KIDDOS_EXPERIENCE_V2" &&
         magic != "KIDDOS_EXPERIENCE_V3"))
        return false;
    const bool hasMusicOptions = magic != "KIDDOS_EXPERIENCE_V1";
    const bool hasApprovalAndOrder = magic == "KIDDOS_EXPERIENCE_V3";

    Experience loaded{};
    constexpr std::size_t kMaximumApprovedItems = 4096;
    for (std::size_t category = 0; category < loaded.modes.size(); ++category) {
        char mode = '\0';
        std::size_t count = 0;
        if (!(in >> mode >> count) || (mode != 'D' && mode != 'C') ||
            count > kMaximumApprovedItems)
            return false;
        loaded.modes[category] =
            mode == 'C' ? PlayMode::Choose : PlayMode::Direct;

        auto& approved = loaded.approvedItems[category];
        approved.reserve(count);
        for (std::size_t index = 0; index < count; ++index) {
            std::string pathValue;
            if (!(in >> std::quoted(pathValue)) ||
                !validRelativeReference(pathValue) ||
                std::find(approved.begin(), approved.end(), pathValue) !=
                    approved.end())
                return false;
            approved.push_back(std::move(pathValue));
        }

        auto& contentApproved = loaded.contentApproved[category];
        if (hasApprovalAndOrder) {
            std::size_t approvedCount = 0;
            if (!(in >> approvedCount) ||
                approvedCount > kMaximumApprovedItems)
                return false;
            contentApproved.reserve(approvedCount);
            for (std::size_t index = 0; index < approvedCount; ++index) {
                std::string pathValue;
                if (!(in >> std::quoted(pathValue)) ||
                    !validRelativeReference(pathValue) ||
                    std::find(contentApproved.begin(), contentApproved.end(),
                              pathValue) != contentApproved.end())
                    return false;
                contentApproved.push_back(std::move(pathValue));
            }
            char order = '\0';
            if (!(in >> order) || (order != 'A' && order != 'M'))
                return false;
            loaded.itemOrder[category] = order == 'M'
                ? ItemOrder::Manual : ItemOrder::Alphabetical;
            for (const auto& value : approved)
                if (std::find(contentApproved.begin(), contentApproved.end(),
                              value) == contentApproved.end())
                    return false;
        } else {
            contentApproved = approved;
            // V1/V2 stored the child collection in parent-defined order.
            // Retain that order when upgrading the file.
            loaded.itemOrder[category] = approved.empty()
                ? ItemOrder::Alphabetical : ItemOrder::Manual;
        }
    }

    if (hasMusicOptions) {
        char shuffle = '\0';
        char repeat = '\0';
        if (!(in >> shuffle >> repeat) ||
            (shuffle != '0' && shuffle != '1') ||
            (repeat != '0' && repeat != '1'))
            return false;
        loaded.musicShuffle = shuffle == '1';
        loaded.musicRepeatPlaylist = repeat == '1';
    }

    std::string extra;
    if (in >> extra) return false;
    experience = std::move(loaded);
    return true;
}

bool saveExperience(const fs::path& path, const Experience& experience) {
    constexpr std::size_t kMaximumApprovedItems = 4096;
    for (std::size_t category = 0; category < experience.approvedItems.size();
         ++category) {
        const auto& approved = experience.approvedItems[category];
        const auto& contentApproved = experience.contentApproved[category];
        if (approved.size() > kMaximumApprovedItems ||
            contentApproved.size() > kMaximumApprovedItems)
            return false;
        const auto validUnique = [](const std::vector<std::string>& values) {
            for (std::size_t index = 0; index < values.size(); ++index)
                if (!validRelativeReference(values[index]) ||
                    std::find(values.begin(), values.begin() + index,
                              values[index]) != values.begin() + index)
                    return false;
            return true;
        };
        if (!validUnique(approved) || !validUnique(contentApproved) ||
            (experience.itemOrder[category] != ItemOrder::Alphabetical &&
             experience.itemOrder[category] != ItemOrder::Manual))
            return false;
        std::size_t additionalApproved = 0;
        for (const auto& value : approved)
            if (std::find(contentApproved.begin(), contentApproved.end(),
                          value) == contentApproved.end())
                ++additionalApproved;
        if (additionalApproved > kMaximumApprovedItems -
                                contentApproved.size())
            return false;
    }

    std::error_code ec;
    if (!path.parent_path().empty())
        fs::create_directories(path.parent_path(), ec);
    if (ec) return false;

    fs::path temp = path;
    temp += ".tmp";
    {
        std::ofstream out(temp, std::ios::trunc);
        if (!out) return false;
        out << "KIDDOS_EXPERIENCE_V3\n";
        for (std::size_t category = 0;
             category < experience.modes.size(); ++category) {
            const auto mode = experience.modes[category];
            if (mode != PlayMode::Direct && mode != PlayMode::Choose) {
                out.close();
                fs::remove(temp, ec);
                return false;
            }
            const auto& approved = experience.approvedItems[category];
            out << (mode == PlayMode::Choose ? 'C' : 'D') << ' '
                << approved.size() << '\n';
            for (const auto& value : approved)
                out << std::quoted(value) << '\n';
            std::vector<std::string> allApproved =
                experience.contentApproved[category];
            for (const auto& value : approved)
                if (std::find(allApproved.begin(), allApproved.end(), value) ==
                    allApproved.end())
                    allApproved.push_back(value);
            out << allApproved.size() << '\n';
            for (const auto& value : allApproved)
                out << std::quoted(value) << '\n';
            out << (experience.itemOrder[category] == ItemOrder::Manual
                        ? 'M' : 'A') << '\n';
        }
        out << (experience.musicShuffle ? '1' : '0') << ' '
            << (experience.musicRepeatPlaylist ? '1' : '0') << '\n';
        if (!out) {
            out.close();
            fs::remove(temp, ec);
            return false;
        }
    }
    fs::rename(temp, path, ec);
    if (ec) {
        fs::remove(temp, ec);
        return false;
    }
    return true;
}

bool loadOrMigrateExperience(const fs::path& path,
                             const Slots& legacySlots,
                             Experience& experience,
                             bool* migrated) {
    if (migrated) *migrated = false;
    std::error_code error;
    const bool exists = fs::exists(path, error);
    if (error) return false;
    if (exists) {
        std::ifstream versionInput(path);
        std::string version;
        if (!std::getline(versionInput, version)) return false;
        const bool needsUpgrade = version != "KIDDOS_EXPERIENCE_V3";
        Experience loaded{};
        if (!loadExperience(path, loaded)) return false;
        bool changed = needsUpgrade;
        for (std::size_t category = 0; category < legacySlots.size();
             ++category) {
            auto& contentApproved = loaded.contentApproved[category];
            if (needsUpgrade &&
                loaded.modes[category] == PlayMode::Direct &&
                !legacySlots[category][0].empty()) {
                auto& ordered = loaded.approvedItems[category];
                const auto& direct = legacySlots[category][0];
                if (std::find(ordered.begin(), ordered.end(), direct) ==
                    ordered.end())
                    ordered.push_back(direct);
            }
            for (const auto& reference : legacySlots[category]) {
                if (!reference.empty() &&
                    std::find(contentApproved.begin(), contentApproved.end(),
                              reference) == contentApproved.end()) {
                    contentApproved.push_back(reference);
                    changed = true;
                }
            }
        }
        if (changed && !saveExperience(path, loaded)) return false;
        experience = std::move(loaded);
        if (migrated) *migrated = changed;
        return true;
    }

    Experience initial{};
    for (std::size_t category = 0;
         category < legacySlots.size(); ++category) {
        auto& approved = initial.approvedItems[category];
        auto& contentApproved = initial.contentApproved[category];
        for (const auto& reference : legacySlots[category]) {
            if (!reference.empty() &&
                std::find(approved.begin(), approved.end(), reference) ==
                    approved.end())
                approved.push_back(reference);
            if (!reference.empty() &&
                std::find(contentApproved.begin(), contentApproved.end(),
                          reference) == contentApproved.end())
                contentApproved.push_back(reference);
        }
        if (!approved.empty())
            initial.itemOrder[category] = ItemOrder::Manual;
    }
    if (!saveExperience(path, initial)) return false;
    experience = std::move(initial);
    if (migrated) *migrated = true;
    return true;
}

bool assign(Slots& slots, Category category, std::size_t slot,
            const std::string& relativePath) {
    const auto c = static_cast<std::size_t>(category);
    if (c >= slots.size() || slot >= 4 ||
        !validRelativeReference(relativePath)) return false;
    for (auto& existing : slots[c])
        if (existing == relativePath) existing.clear();
    slots[c][slot] = relativePath;
    return true;
}

bool clear(Slots& slots, Category category, std::size_t slot) {
    const auto c = static_cast<std::size_t>(category);
    if (c >= slots.size() || slot >= 4) return false;
    slots[c][slot].clear();
    return true;
}

std::array<const Item*, 4> resolveSlots(
    const fs::path& romRoot, const Slots& slots, Category category,
    const std::vector<Item>& items) {
    std::array<const Item*, 4> resolved{};
    const auto c = static_cast<std::size_t>(category);
    if (c >= slots.size()) return resolved;

    for (std::size_t slot = 0; slot < resolved.size(); ++slot) {
        if (slots[c][slot].empty()) continue;

        for (const auto& item : items) {
            std::error_code ec;
            const auto relative = fs::relative(item.path, romRoot, ec);
            if (!ec && !relative.empty() &&
                relative.generic_string() == slots[c][slot]) {
                resolved[slot] = &item;
                break;
            }
        }
    }
    return resolved;
}

std::vector<Item> resolveExperience(
    const fs::path& romRoot, const Slots& slots,
    const Experience& experience, Category category,
    const std::vector<Item>& items) {
    std::vector<Item> resolved;
    const auto index = static_cast<std::size_t>(category);
    if (index >= experience.modes.size() || index >= slots.size())
        return resolved;

    std::vector<std::string> references;
    if (experience.modes[index] == PlayMode::Direct) {
        if (!slots[index][0].empty()) references.push_back(slots[index][0]);
    } else {
        references = experience.approvedItems[index];
    }

    for (const auto& reference : references) {
        const auto found = std::find_if(items.begin(), items.end(),
            [&](const Item& item) {
                std::error_code error;
                const auto relative = fs::relative(item.path, romRoot, error);
                if (error) return false;
                return relative.generic_string() == reference;
            });
        if (found != items.end()) resolved.push_back(*found);
    }
    if (experience.itemOrder[index] == ItemOrder::Alphabetical) {
        std::sort(resolved.begin(), resolved.end(),
            [](const Item& left, const Item& right) {
                return naturalLess(left.title, right.title);
            });
    }
    return resolved;
}

bool loadConfiguredItems(const fs::path& romRoot,
                         const fs::path& slotsPath,
                         const fs::path& experiencePath,
                         Category category,
                         std::vector<Item>& items,
                         const std::vector<fs::path>& coreRoots) {
    Slots slots{};
    Experience experience{};
    if (!loadSlots(slotsPath, slots) ||
        !loadExperience(experiencePath, experience))
        return false;

    const auto discovered = discover(romRoot, category, coreRoots);
    auto resolved = resolveExperience(
        romRoot, slots, experience, category, discovered);
    items = std::move(resolved);
    return true;
}

} // namespace KiddosLibrary
