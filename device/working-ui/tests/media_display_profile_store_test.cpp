// SPDX-License-Identifier: GPL-3.0-or-later

#include "../services/MediaDisplayProfileStore.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <unistd.h>

namespace fs = std::filesystem;

int main() {
    char temporary[] = "/tmp/kiddos-media-display-profile-XXXXXX";
    char* directory = mkdtemp(temporary);
    assert(directory);
    const fs::path root(directory);
    const fs::path path = root / "settings/media-display-profiles.conf";
    KiddosServices::MediaDisplayProfileStore store(path);
    KiddosDisplay::Scaling movies;
    KiddosDisplay::Scaling tv;

    assert(store.scalingForCategory("movies", movies));
    assert(store.scalingForCategory("tvshows", tv));
    assert(movies == KiddosDisplay::Scaling::Fit);
    assert(tv == KiddosDisplay::Scaling::Fit);
    assert(!store.scalingForCategory("music", movies));
    assert(!store.setScalingForCategory(
        "music", KiddosDisplay::Scaling::Stretch));

    assert(store.setScalingForCategory(
        "movies", KiddosDisplay::Scaling::Stretch));
    assert(store.scalingForCategory("movies", movies));
    assert(store.scalingForCategory("tvshows", tv));
    assert(movies == KiddosDisplay::Scaling::Stretch);
    assert(tv == KiddosDisplay::Scaling::Fit);
    assert(store.setScalingForCategory(
        "tvshows", KiddosDisplay::Scaling::Stretch));
    assert(store.setScalingForCategory(
        "movies", KiddosDisplay::Scaling::Fit));
    assert(store.scalingForCategory("movies", movies));
    assert(store.scalingForCategory("tvshows", tv));
    assert(movies == KiddosDisplay::Scaling::Fit);
    assert(tv == KiddosDisplay::Scaling::Stretch);

    {
        std::ifstream input(path);
        const std::string contents((std::istreambuf_iterator<char>(input)),
                                   std::istreambuf_iterator<char>());
        assert(contents.find("category \"movies\" \"fit\"") !=
               std::string::npos);
        assert(contents.find("category \"tvshows\" \"stretch\"") !=
               std::string::npos);
    }
    assert(!store.setScalingForCategory(
        "movies", static_cast<KiddosDisplay::Scaling>(7)));
    {
        std::ofstream corrupt(path, std::ios::trunc);
        corrupt << "invalid\n";
    }
    assert(!store.scalingForCategory("movies", movies));
    assert(!store.setScalingForCategory(
        "tvshows", KiddosDisplay::Scaling::Fit));

    fs::remove_all(root);
    return 0;
}
