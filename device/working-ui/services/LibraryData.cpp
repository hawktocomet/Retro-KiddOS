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

namespace {

bool readExperience(const fs::path& path, Experience& experience,
                    std::array<bool, 4>* legacyAlphabetical) {
    std::ifstream in(path);
    if (!in) return false;

    std::string magic;
    if (!std::getline(in, magic) ||
        (magic != "KIDDOS_EXPERIENCE_V1" &&
         magic != "KIDDOS_EXPERIENCE_V2" &&
         magic != "KIDDOS_EXPERIENCE_V3" &&
         magic != "KIDDOS_EXPERIENCE_V4" &&
         magic != "KIDDOS_EXPERIENCE_V5"))
        return false;
    const bool hasMusicOptions = magic != "KIDDOS_EXPERIENCE_V1";
    const bool hasApprovalAndOrder = magic == "KIDDOS_EXPERIENCE_V3";
    const bool isCurrent = magic == "KIDDOS_EXPERIENCE_V5";

    Experience loaded{};
    constexpr std::size_t kMaximumCollectionItems = 4096;
    std::array<bool, 4> alphabetical{};
    for (std::size_t category = 0; category < loaded.modes.size(); ++category) {
        char mode = '\0';
        std::size_t count = 0;
        if (!(in >> mode >> count) || (mode != 'D' && mode != 'C') ||
            count > kMaximumCollectionItems)
            return false;
        loaded.modes[category] =
            mode == 'C' ? PlayMode::Choose : PlayMode::Direct;

        auto& order = loaded.collectionOrder[category];
        order.reserve(count);
        for (std::size_t index = 0; index < count; ++index) {
            std::string pathValue;
            if (!(in >> std::quoted(pathValue)) ||
                !validRelativeReference(pathValue) ||
                std::find(order.begin(), order.end(), pathValue) !=
                    order.end())
                return false;
            order.push_back(std::move(pathValue));
        }

        if (hasApprovalAndOrder) {
            std::size_t approvedCount = 0;
            if (!(in >> approvedCount) ||
                approvedCount > kMaximumCollectionItems)
                return false;
            std::vector<std::string> formerlyAvailable;
            formerlyAvailable.reserve(approvedCount);
            for (std::size_t index = 0; index < approvedCount; ++index) {
                std::string pathValue;
                if (!(in >> std::quoted(pathValue)) ||
                    !validRelativeReference(pathValue) ||
                    std::find(formerlyAvailable.begin(), formerlyAvailable.end(),
                              pathValue) != formerlyAvailable.end())
                    return false;
                formerlyAvailable.push_back(std::move(pathValue));
            }
            char order = '\0';
            if (!(in >> order) || (order != 'A' && order != 'M'))
                return false;
            alphabetical[category] = order == 'A';
            for (const auto& value : loaded.collectionOrder[category])
                if (std::find(formerlyAvailable.begin(), formerlyAvailable.end(),
                              value) == formerlyAvailable.end())
                    return false;
            // Hidden entries were not part of the previous child collection.
            // They become available after the installed catalog is merged.
        } else {
            alphabetical[category] = false;
        }
        if (isCurrent) alphabetical[category] = false;
    }

    if (hasMusicOptions) {
        char shuffle = '\0';
        if (!(in >> shuffle) || (shuffle != '0' && shuffle != '1'))
            return false;
        loaded.musicShuffle = shuffle == '1';
        // V2 through V4 stored a second, now-retired repeat flag. Consume and
        // validate it during migration, but never preserve or apply it: music
        // playlists always loop in the current player.
        if (magic != "KIDDOS_EXPERIENCE_V5") {
            char ignoredRepeat = '\0';
            if (!(in >> ignoredRepeat) ||
                (ignoredRepeat != '0' && ignoredRepeat != '1'))
                return false;
        }
    }

    std::string extra;
    if (in >> extra) return false;
    experience = std::move(loaded);
    if (legacyAlphabetical) *legacyAlphabetical = alphabetical;
    return true;
}

std::vector<std::string> sortedCatalogReferences(
    const fs::path& romRoot, const std::vector<Item>& catalog) {
    std::vector<const Item*> sorted;
    sorted.reserve(catalog.size());
    for (const auto& item : catalog) sorted.push_back(&item);
    std::sort(sorted.begin(), sorted.end(), [](const Item* left,
                                                const Item* right) {
        if (naturalLess(left->title, right->title)) return true;
        if (naturalLess(right->title, left->title)) return false;
        return left->path < right->path;
    });
    std::vector<std::string> references;
    references.reserve(sorted.size());
    for (const Item* item : sorted) {
        std::error_code ec;
        const auto relative = fs::relative(item->path, romRoot, ec);
        if (ec || relative.empty()) continue;
        const auto reference = relative.generic_string();
        if (validRelativeReference(reference) &&
            std::find(references.begin(), references.end(), reference) ==
                references.end())
            references.push_back(reference);
    }
    return references;
}

void mergeInstalledOrder(std::vector<std::string>& order,
                         const std::vector<std::string>& installed,
                         bool resetToAlphabetical) {
    if (resetToAlphabetical) order.clear();
    order.erase(std::remove_if(order.begin(), order.end(),
        [&](const std::string& reference) {
            return std::find(installed.begin(), installed.end(), reference) ==
                   installed.end();
        }), order.end());
    for (const auto& reference : installed)
        if (std::find(order.begin(), order.end(), reference) == order.end())
            order.push_back(reference);
}

} // namespace

bool loadExperience(const fs::path& path, Experience& experience) {
    return readExperience(path, experience, nullptr);
}

bool saveExperience(const fs::path& path, const Experience& experience) {
    constexpr std::size_t kMaximumCollectionItems = 4096;
    for (std::size_t category = 0;
         category < experience.collectionOrder.size(); ++category) {
        const auto& order = experience.collectionOrder[category];
        if (order.size() > kMaximumCollectionItems)
            return false;
        const auto validUnique = [](const std::vector<std::string>& values) {
            for (std::size_t index = 0; index < values.size(); ++index)
                if (!validRelativeReference(values[index]) ||
                    std::find(values.begin(), values.begin() + index,
                              values[index]) != values.begin() + index)
                    return false;
            return true;
        };
        if (!validUnique(order))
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
        out << "KIDDOS_EXPERIENCE_V5\n";
        for (std::size_t category = 0;
             category < experience.modes.size(); ++category) {
            const auto mode = experience.modes[category];
            if (mode != PlayMode::Direct && mode != PlayMode::Choose) {
                out.close();
                fs::remove(temp, ec);
                return false;
            }
            const auto& order = experience.collectionOrder[category];
            out << (mode == PlayMode::Choose ? 'C' : 'D') << ' '
                << order.size() << '\n';
            for (const auto& value : order)
                out << std::quoted(value) << '\n';
        }
        out << (experience.musicShuffle ? '1' : '0') << '\n';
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
                             bool* migrated,
                             const std::array<std::vector<Item>, 4>* catalogs,
                             const fs::path& romRoot) {
    if (migrated) *migrated = false;
    std::error_code error;
    const bool exists = fs::exists(path, error);
    if (error) return false;
    if (exists) {
        std::ifstream versionInput(path);
        std::string version;
        if (!std::getline(versionInput, version)) return false;
        const bool needsUpgrade = version != "KIDDOS_EXPERIENCE_V5";
        Experience loaded{};
        std::array<bool, 4> legacyAlphabetical{};
        if (!readExperience(path, loaded, &legacyAlphabetical)) return false;
        bool changed = needsUpgrade;
        for (std::size_t category = 0; category < legacySlots.size();
             ++category) {
            auto& order = loaded.collectionOrder[category];
            if (catalogs) {
                const auto installed = sortedCatalogReferences(
                    romRoot, (*catalogs)[category]);
                if (needsUpgrade && legacyAlphabetical[category]) {
                    const auto& catalog = (*catalogs)[category];
                    const auto titleFor = [&](const std::string& reference) {
                        const auto found = std::find_if(catalog.begin(),
                            catalog.end(), [&](const Item& item) {
                                std::error_code ec;
                                const auto relative = fs::relative(
                                    item.path, romRoot, ec);
                                return !ec && relative.generic_string() == reference;
                            });
                        return found == catalog.end() ? reference : found->title;
                    };
                    std::stable_sort(order.begin(), order.end(),
                        [&](const std::string& left, const std::string& right) {
                            const auto leftTitle = titleFor(left);
                            const auto rightTitle = titleFor(right);
                            if (naturalLess(leftTitle, rightTitle)) return true;
                            if (naturalLess(rightTitle, leftTitle)) return false;
                            return left < right;
                        });
                }
                const auto previous = order;
                mergeInstalledOrder(order, installed, false);
                if (order != previous) changed = true;
            } else {
                for (const auto& reference : legacySlots[category]) {
                    if (!reference.empty() &&
                        std::find(order.begin(), order.end(), reference) ==
                            order.end()) {
                        order.push_back(reference);
                        changed = true;
                    }
                }
            }
        }
        if (changed) {
            if (needsUpgrade) {
                fs::path backup = path;
                backup += ".pre-v5";
                std::error_code backupError;
                if (!fs::exists(backup, backupError) && !backupError) {
                    fs::copy_file(path, backup,
                                  fs::copy_options::none, backupError);
                    if (backupError) return false;
                }
            }
            if (!saveExperience(path, loaded)) return false;
        }
        experience = std::move(loaded);
        if (migrated) *migrated = changed;
        return true;
    }

    Experience initial{};
    for (std::size_t category = 0;
         category < legacySlots.size(); ++category) {
        auto& order = initial.collectionOrder[category];
        if (catalogs) {
            order = sortedCatalogReferences(
                romRoot, (*catalogs)[category]);
        } else {
            for (const auto& reference : legacySlots[category])
                if (!reference.empty() &&
                    std::find(order.begin(), order.end(), reference) ==
                        order.end())
                    order.push_back(reference);
        }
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
        references = experience.collectionOrder[index];
        auto remaining = sortedCatalogReferences(romRoot, items);
        for (const auto& reference : remaining)
            if (std::find(references.begin(), references.end(), reference) ==
                references.end())
                references.push_back(reference);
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
    return resolved;
}

bool loadConfiguredCatalogs(const fs::path& romRoot,
                            const fs::path& slotsPath,
                            const fs::path& experiencePath,
                            CatalogItems& items,
                            const std::vector<fs::path>& coreRoots) {
    Slots slots{};
    Experience experience{};
    if (!loadSlots(slotsPath, slots)) return false;
    const std::array<Category, 4> categories = {
        Category::Games, Category::Movies, Category::Music, Category::TVShows
    };
    std::array<std::vector<Item>, 4> catalogs;
    for (std::size_t index = 0; index < categories.size(); ++index)
        catalogs[index] = discover(romRoot, categories[index], coreRoots);
    if (!loadOrMigrateExperience(
            experiencePath, slots, experience, nullptr, &catalogs, romRoot))
        return false;

    CatalogItems resolved;
    for (const auto category : categories) {
        const auto index = static_cast<std::size_t>(category);
        resolved[index] = resolveExperience(
            romRoot, slots, experience, category, catalogs[index]);
    }
    items = std::move(resolved);
    return true;
}

bool loadConfiguredItems(const fs::path& romRoot,
                         const fs::path& slotsPath,
                         const fs::path& experiencePath,
                         Category category,
                         std::vector<Item>& items,
                         const std::vector<fs::path>& coreRoots) {
    const auto index = static_cast<std::size_t>(category);
    if (index >= 4) return false;
    CatalogItems catalogs;
    if (!loadConfiguredCatalogs(romRoot, slotsPath, experiencePath,
                                catalogs, coreRoots))
        return false;
    items = std::move(catalogs[index]);
    return true;
}

} // namespace KiddosLibrary
