#include "MusicCatalog.hpp"
#include "LibraryData.hpp"
#include "MusicPlaylistConfig.hpp"
#include "../models/Models.hpp"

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
    std::size_t i = 0;
    while (i < stem.size() && stem[i] >= '0' && stem[i] <= '9') ++i;
    if (i > 0 && i < stem.size()) {
        std::size_t j = i;
        while (j < stem.size() && (stem[j] == ' ' || stem[j] == '-' || stem[j] == '.' || stem[j] == '_')) ++j;
        if (j > i && j < stem.size()) {
            stem.erase(0, j);
        }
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
    std::vector<KiddosMusicPlaylist> nextPlaylists;
    nextPlaylists.reserve(items.size());
    for (const auto& item : items) {
        KiddosMusicPlaylist playlist;
        playlist.title = item.title;
        playlist.path = item.path;
        playlist.artwork = item.artwork;
        playlist.playbackMode = readMusicPlaybackMode(item.path);
        for (const auto& path : item.files) {
            playlist.tracks.push_back({
                cleanTrackStem(std::filesystem::path(path).stem().string()), path
            });
        }
        nextPlaylists.push_back(std::move(playlist));
    }

    playlistItems = std::move(nextPlaylists);
    std::printf("KiddOS: loaded %zu configured music playlists\n",
                playlistItems.size());
    return true;
}
}
