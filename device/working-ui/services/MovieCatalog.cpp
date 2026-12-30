#include "MovieCatalog.hpp"
#include "LibraryData.hpp"
#include "../models/Models.hpp"

#include <cstdio>
#include <filesystem>
#include <vector>

namespace KiddosServices {
namespace {
constexpr const char* kRoot = "/storage/roms";
constexpr const char* kSlots = "/storage/.config/kiddos/slots.conf";
constexpr const char* kExperience = "/storage/.config/kiddos/experience.conf";
std::vector<Movie> movieItems;
}

const std::vector<Movie>& movies() { return movieItems; }

bool loadMovies() {
    std::vector<KiddosLibrary::Item> items;
    if (!KiddosLibrary::loadConfiguredItems(
            kRoot, kSlots, kExperience,
            KiddosLibrary::Category::Movies, items)) {
        std::fprintf(stderr, "KiddOS: unable to load configured movies\n");
        return false;
    }
    return loadMovies(items);
}

bool loadMovies(const std::vector<KiddosLibrary::Item>& items) {
    std::vector<Movie> next;
    next.reserve(items.size());
    for (const auto& item : items) {
        Movie movie;
        movie.title = item.title;
        movie.path = item.path;
        movie.artwork = item.artwork;
        next.push_back(std::move(movie));
    }

    movieItems = std::move(next);
    std::printf("KiddOS: loaded %zu configured movies\n", movieItems.size());
    return true;
}
}
