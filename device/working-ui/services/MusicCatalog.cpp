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
}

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
                std::filesystem::path(path).stem().string(), path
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
