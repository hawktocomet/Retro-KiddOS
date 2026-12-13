// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../BrightnessSettingsStore.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <cstdlib>
#include <unistd.h>

namespace {
int failures = 0;

void check(const char* name, bool passed) {
    std::cout << (passed ? "PASS: " : "FAIL: ") << name << '\n';
    if (!passed)
        ++failures;
}

bool contentsEqual(const std::string& path, const std::string& expected) {
    std::ifstream input(path);
    return std::string(std::istreambuf_iterator<char>(input),
                       std::istreambuf_iterator<char>()) == expected;
}

void writeContents(const std::string& path, const std::string& contents) {
    std::ofstream output(path, std::ios::trunc);
    output << contents;
}
}

int main() {
    const char* temporaryRoot = std::getenv("TMPDIR");
    std::string directoryTemplate =
        std::string(temporaryRoot && *temporaryRoot ? temporaryRoot : "/tmp") +
        "/kiddos-brightness-store-XXXXXX";
    char* directory = mkdtemp(directoryTemplate.data());
    if (directory == nullptr) {
        std::cerr << "Could not create temporary test directory\n";
        return 1;
    }

    const std::string root(directory);
    const std::string path = root + "/brightness.conf";
    kiddos::BrightnessSettingsStore store(path);

    int percent = 0;
    bool migrated = false;
    check("initialize from legacy hardware 51 as logical 50",
          store.loadOrInitialize(51, 99, true, percent, migrated) &&
          percent == 50 && migrated &&
          contentsEqual(path, "version=1\npercent=50\n"));

    check("save rounds selection to fixed increments", store.save(68) &&
          contentsEqual(path, "version=1\npercent=70\n"));
    kiddos::BrightnessSettingsStore restarted(path);
    check("restart restores saved normal brightness",
          restarted.loadOrInitialize(1, 99, true, percent, migrated) &&
          percent == 70 && !migrated);

    writeContents(path, "version=1\nbrightness=61\n");
    check("normalize legacy persisted brightness 61 to 60",
          store.loadOrInitialize(51, 99, true, percent, migrated) &&
          percent == 60 && migrated &&
          contentsEqual(path, "version=1\npercent=60\n"));

    writeContents(path, "51\n");
    check("migrate legacy bare brightness value",
          store.loadOrInitialize(70, 99, true, percent, migrated) &&
          percent == 50 && migrated &&
          contentsEqual(path, "version=1\npercent=50\n"));

    writeContents(path, "version=1\npercent=not-a-number\n");
    check("reject malformed existing settings without overwriting",
          !store.loadOrInitialize(50, 99, true, percent, migrated) &&
          contentsEqual(path, "version=1\npercent=not-a-number\n"));

    std::filesystem::remove_all(root);
    if (failures != 0) {
        std::cerr << failures << " brightness-store test(s) failed\n";
        return 1;
    }
    std::cout << "All brightness settings store tests passed\n";
    return 0;
}
