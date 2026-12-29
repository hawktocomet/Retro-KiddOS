// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../app/CatalogRefreshController.hpp"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <unistd.h>

namespace {
bool catalogsLoad = true;
int gameLoads = 0;
int movieLoads = 0;
int musicLoads = 0;
int tvLoads = 0;

void writeFile(const std::string& path, const std::string& contents) {
    std::ofstream file(path);
    file << contents;
}

void replaceFile(const std::string& path, const std::string& contents) {
    const std::string replacement = path + ".replacement";
    writeFile(replacement, contents);
    if (std::rename(replacement.c_str(), path.c_str()) != 0) {
        std::perror("rename");
        std::exit(2);
    }
}
}

namespace KiddosServices {
bool loadGameSlots() { ++gameLoads; return catalogsLoad; }
bool loadMovies() { ++movieLoads; return catalogsLoad; }
bool loadMusic() { ++musicLoads; return catalogsLoad; }
bool loadTVShows() { ++tvLoads; return catalogsLoad; }
}

int main() {
    int failures = 0;
    auto check = [&](bool ok, const char* message) {
        std::cout << (ok ? "PASS: " : "FAIL: ") << message << '\n';
        if (!ok) ++failures;
    };

    const char* temporaryRoot = std::getenv("TMPDIR");
    std::string directoryTemplate =
        std::string(temporaryRoot && *temporaryRoot ? temporaryRoot : "/tmp") +
        "/kiddos-catalog-test-XXXXXX";
    char* directory = mkdtemp(directoryTemplate.data());
    if (!directory) {
        std::perror("mkdtemp");
        return 2;
    }

    const std::string path = std::string(directory) + "/slots.conf";
    const std::string experiencePath =
        std::string(directory) + "/experience.conf";
    writeFile(path, "initial");
    writeFile(experiencePath, "initial experience");

    {
        KiddosApp::CatalogRefreshController controller(path, 100);

        check(!controller.poll(1099), "does not poll before one-second interval");
        check(!controller.poll(1100), "unchanged file does not reload");
        check(gameLoads == 0 && movieLoads == 0 &&
              musicLoads == 0 && tvLoads == 0,
              "unchanged file does not load catalogs");

        replaceFile(path, "updated");
        check(controller.poll(2100), "atomic replacement triggers reload");
        check(gameLoads == 1 && movieLoads == 1 &&
              musicLoads == 1 && tvLoads == 1,
              "successful refresh loads all four catalogs");

        replaceFile(path, "failed update");
        catalogsLoad = false;
        check(!controller.poll(3100), "failed catalog load is reported as no refresh");
        check(gameLoads == 2 && movieLoads == 1 &&
              musicLoads == 1 && tvLoads == 1,
              "catalog loading preserves short-circuit order");

        catalogsLoad = true;
        check(controller.poll(4100), "failed refresh is retried successfully");
        check(gameLoads == 3 && movieLoads == 2 &&
              musicLoads == 2 && tvLoads == 2,
              "retry reloads all four catalogs");

        check(!controller.poll(5100), "successful retry records the new file version");

        replaceFile(experiencePath, "choose mode update");
        check(controller.poll(6100),
              "experience mode replacement triggers catalog reload");
        check(gameLoads == 4 && movieLoads == 3 &&
              musicLoads == 3 && tvLoads == 3,
              "experience refresh reloads every category catalog");
        check(!controller.poll(7100),
              "experience refresh records the new file version");

        // SDL is torn down during media playback. Its tick counter may reset.
        controller.resume(10);
        check(!controller.poll(1010), "return from media does not reload unchanged catalogs");
        check(gameLoads == 4 && movieLoads == 3 &&
              musicLoads == 3 && tvLoads == 3,
              "return from media retains the catalog snapshot");
        replaceFile(path, "changed during playback");
        controller.resume(0);
        check(controller.poll(1000), "changes during media playback are not lost");
        check(gameLoads == 5 && movieLoads == 4 &&
              musicLoads == 4 && tvLoads == 4,
              "return refresh still loads all categories after a real change");
    }

    {
        const std::string missingPath = std::string(directory) + "/created-later.conf";
        KiddosApp::CatalogRefreshController controller(missingPath, 0);
        writeFile(missingPath, "created");
        check(controller.poll(1000), "file appearing after startup triggers initial refresh");
    }

    std::filesystem::remove_all(directory);
    return failures == 0 ? 0 : 1;
}
