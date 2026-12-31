#include "../services/RuntimePaths.hpp"

#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>

int main() {
    unsetenv("KIDDOS_UI_ASSET_OVERRIDE_DIR");
    assert(KiddosServices::RuntimePaths::uiAsset("games.png") ==
           "/usr/share/kiddos/ui-assets/games.png");

    const auto root = std::filesystem::temp_directory_path() /
        "kiddos-runtime-paths-test";
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root);
    std::ofstream(root / "games.png") << "authorized override";
    setenv("KIDDOS_UI_ASSET_OVERRIDE_DIR", root.c_str(), 1);
    assert(KiddosServices::RuntimePaths::uiAsset("games.png") ==
           (root / "games.png").string());
    assert(KiddosServices::RuntimePaths::uiAsset("missing.png") ==
           "/usr/share/kiddos/ui-assets/missing.png");
    unsetenv("KIDDOS_UI_ASSET_OVERRIDE_DIR");
    std::filesystem::remove_all(root);
    return 0;
}
