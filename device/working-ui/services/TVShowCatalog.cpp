#include "TVShowCatalog.hpp"
#include "LibraryData.hpp"
#include "../models/Models.hpp"

#include <cstdio>
#include <filesystem>
#include <utility>
#include <vector>

namespace KiddosServices {
namespace {
constexpr const char* kRoot = "/storage/roms";
constexpr const char* kSlots = "/storage/.config/kiddos/slots.conf";
constexpr const char* kExperience = "/storage/.config/kiddos/experience.conf";
std::vector<TVShow> showItems;
}

const std::vector<TVShow>& tvShows() { return showItems; }

bool loadTVShows() {
    std::vector<KiddosLibrary::Item> items;
    if (!KiddosLibrary::loadConfiguredItems(
            kRoot, kSlots, kExperience,
            KiddosLibrary::Category::TVShows, items)) {
        std::fprintf(stderr, "KiddOS: unable to load configured TV seasons\n");
        return false;
    }
    return loadTVShows(items);
}

bool loadTVShows(const std::vector<KiddosLibrary::Item>& items) {
    std::vector<TVShow> next;
    next.reserve(items.size());
    for (const auto& item : items) {
        TVShow show;
        show.title = item.title;
        show.directory = item.path;
        show.artwork = item.artwork;
        show.episodes = item.files;
        next.push_back(std::move(show));
    }

    showItems = std::move(next);
    std::printf("KiddOS: loaded %zu configured TV seasons\n", showItems.size());
    return true;
}
}
