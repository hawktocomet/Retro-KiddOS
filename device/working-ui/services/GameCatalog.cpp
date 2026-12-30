#include "GameCatalog.hpp"

#include "LibraryData.hpp"

#include <cstdio>
#include <string>
#include <vector>

namespace KiddosServices {
namespace {
constexpr const char* kRoot = "/storage/roms";
constexpr const char* kSlots = "/storage/.config/kiddos/slots.conf";
constexpr const char* kExperience = "/storage/.config/kiddos/experience.conf";
const std::vector<std::filesystem::path> kCoreRoots = {
    "/storage/cores", "/usr/lib/libretro"
};
std::vector<Game> gameItems;

}

const std::vector<Game>& games() { return gameItems; }

bool loadGameSlots() {
    std::vector<KiddosLibrary::Item> items;
    if (!KiddosLibrary::loadConfiguredItems(
            kRoot, kSlots, kExperience,
            KiddosLibrary::Category::Games, items, kCoreRoots)) {
        std::fprintf(stderr, "KiddOS: unable to load configured games\n");
        return false;
    }
    return loadGameSlots(items);
}

bool loadGameSlots(const std::vector<KiddosLibrary::Item>& items) {
    std::vector<Game> next;
    next.reserve(items.size());
    for (const auto& item : items) {
        Game game;
        game.name = item.title;
        game.rom = item.path;
        game.platform = item.platform;
        game.image = item.artwork;
        game.available = true;
        next.push_back(std::move(game));
        std::printf("KiddOS: configured game %s (%s)\n",
                    item.title.c_str(), item.platform.c_str());
    }
    gameItems = std::move(next);
    return true;
}
}
