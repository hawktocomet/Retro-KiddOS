// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../BrightnessLimitStore.hpp"

#include <filesystem>
#include <fstream>
#include <cstdio>
#include <unistd.h>

namespace {
int failures = 0;
void check(bool ok, const char* label) {
    std::printf("%s: %s\n", ok ? "PASS" : "FAIL", label);
    if (!ok) ++failures;
}
}
int main() {
    const auto directory = std::filesystem::temp_directory_path() /
        ("kiddos-brightness-limit-" + std::to_string(getpid()));
    std::filesystem::create_directories(directory);
    const auto path = directory / "brightness-limit.conf";
    kiddos::BrightnessLimitStore store(path.string());
    int maximum = -1;
    check(store.loadOrDefault(maximum) && maximum == 100,
          "missing maximum keeps the unrestricted 100 percent default");
    check(store.save(60), "parent maximum persists atomically");
    maximum = -1;
    check(store.loadOrDefault(maximum) && maximum == 60,
          "configured maximum reloads after restart");
    check(!store.save(55), "unsupported maximum step is rejected");
    maximum = -1;
    check(store.loadOrDefault(maximum) && maximum == 60,
          "invalid update leaves the saved maximum unchanged");
    {
        std::ofstream invalid(path, std::ios::trunc);
        invalid << "version=1\nmaximum=120\n";
    }
    maximum = 70;
    check(!store.loadOrDefault(maximum) && maximum == 70,
          "malformed existing settings are preserved and rejected");
    std::filesystem::remove_all(directory);
    return failures == 0 ? 0 : 1;
}
