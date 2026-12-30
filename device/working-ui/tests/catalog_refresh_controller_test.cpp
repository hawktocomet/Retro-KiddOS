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
int catalogLoads = 0;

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
bool loadAllCatalogs() { ++catalogLoads; return catalogsLoad; }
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
        check(catalogLoads == 0, "unchanged file does not load catalogs");

        replaceFile(path, "updated");
        check(controller.poll(2100), "atomic replacement triggers reload");
        check(catalogLoads == 1,
              "successful refresh runs one shared catalog load");

        replaceFile(path, "failed update");
        catalogsLoad = false;
        check(!controller.poll(3100), "failed catalog load is reported as no refresh");
        check(catalogLoads == 2,
              "failed shared catalog load is attempted once");

        catalogsLoad = true;
        check(controller.poll(4100), "failed refresh is retried successfully");
        check(catalogLoads == 3,
              "retry reruns the shared catalog pass once");

        check(!controller.poll(5100), "successful retry records the new file version");

        replaceFile(experiencePath, "choose mode update");
        check(controller.poll(6100),
              "experience mode replacement triggers catalog reload");
        check(catalogLoads == 4,
              "experience refresh reruns one shared catalog pass");
        check(!controller.poll(7100),
              "experience refresh records the new file version");

        // SDL is torn down during media playback. Its tick counter may reset.
        controller.resume(10);
        check(!controller.poll(1010), "return from media does not reload unchanged catalogs");
        check(catalogLoads == 4,
              "return from media retains the catalog snapshot");
        replaceFile(path, "changed during playback");
        controller.resume(0);
        check(controller.poll(1000), "changes during media playback are not lost");
        check(catalogLoads == 5,
              "return refresh shares one load across all categories");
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
