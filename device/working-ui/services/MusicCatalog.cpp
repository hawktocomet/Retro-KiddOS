#include "MusicCatalog.hpp"
#include "LibraryData.hpp"
#include "MusicPlaylistConfig.hpp"
#include "MusicMetadataReader.hpp"
#include "../models/Models.hpp"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace KiddosServices {
namespace {
constexpr const char* kRoot = "/storage/roms";
constexpr const char* kSlots = "/storage/.config/kiddos/slots.conf";
constexpr const char* kExperience = "/storage/.config/kiddos/experience.conf";
std::vector<KiddosMusicPlaylist> playlistItems;

std::string cleanTrackStem(std::string stem) {
    // 1. Strip leading track/chapter numbers like "01 - ", "01. ", "01_" first
    std::size_t i = 0;
    while (i < stem.size() && stem[i] >= '0' && stem[i] <= '9') ++i;
    if (i > 0 && i < stem.size()) {
        std::size_t j = i;
        while (j < stem.size() && (stem[j] == ' ' || stem[j] == '-' || stem[j] == '.' || stem[j] == '_')) ++j;
        if (j > i && j < stem.size()) {
            stem.erase(0, j);
        }
    }
    // 2. Strip trailing bitrate/archive suffixes like _64kb, _128kb, _librivox
    for (const char* suffix : {"_64kb", "_128kb", "_32kb", "_librivox", "-64kb", "-128kb"}) {
        const std::string sfx(suffix);
        if (stem.size() > sfx.size() &&
            stem.compare(stem.size() - sfx.size(), sfx.size(), sfx) == 0) {
            stem.erase(stem.size() - sfx.size());
        }
    }
    // 3. Detect LibriVox pattern: <bookslug>_<digits>_<author>
    if (stem.find(' ') == std::string::npos && stem.find('_') != std::string::npos) {
        const std::size_t firstUs = stem.find('_');
        const std::size_t secondUs = stem.find('_', firstUs + 1);
        if (firstUs != std::string::npos) {
            const std::string mid = secondUs == std::string::npos
                ? stem.substr(firstUs + 1)
                : stem.substr(firstUs + 1, secondUs - firstUs - 1);
            if (!mid.empty() && std::all_of(mid.begin(), mid.end(),
                    [](unsigned char c) { return c >= '0' && c <= '9'; })) {
                int num = std::stoi(mid);
                char buf[32];
                std::snprintf(buf, sizeof(buf), "Chapter %d", num);
                return buf;
            }
        }
        std::replace(stem.begin(), stem.end(), '_', ' ');
    }
    return stem;
}
} // namespace

const std::vector<KiddosMusicPlaylist>& musicPlaylists() { return playlistItems; }

bool loadMusic() {
    std::vector<KiddosLibrary::Item> items;
    if (!KiddosLibrary::loadConfiguredItems(
            kRoot, kSlots, kExperience,
            KiddosLibrary::Category::Music, items)) {
        std::fprintf(stderr, "KiddOS: unable to load configured music\n");
        return false;
    }
    return loadMusic(items);
}

bool loadMusic(const std::vector<KiddosLibrary::Item>& items) {
    std::vector<KiddosMusicPlaylist> nextPlaylists;
    nextPlaylists.reserve(items.size());
    for (const auto& item : items) {
        KiddosMusicPlaylist playlist;
        playlist.title = item.title;
        playlist.path = item.path;
        playlist.artwork = item.artwork;
        playlist.playbackMode = readMusicPlaybackMode(item.path);
        for (const auto& path : item.files) {
            std::string displayTitle = cleanTrackStem(
                std::filesystem::path(path).stem().string());
            if (playlist.playbackMode != MusicPlaybackMode::Story) {
                const auto meta = readMusicMetadata(path);
                if (!meta.title.empty() && meta.title.find('_') == std::string::npos) {
                    displayTitle = cleanTrackStem(meta.title);
                }
            }
            playlist.tracks.push_back({std::move(displayTitle), path});
        }
        nextPlaylists.push_back(std::move(playlist));
    }

    playlistItems = std::move(nextPlaylists);
    std::printf("KiddOS: loaded %zu configured music playlists\n",
                playlistItems.size());
    return true;
}
}
