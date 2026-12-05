// SPDX-License-Identifier: GPL-3.0-or-later

#include "../AudioSettingsStore.hpp"

#include <cstdio>
#include <fstream>
#include <string>
#include <sys/stat.h>

namespace {
int failures = 0;
void check(const char* name, bool condition) {
    std::printf("%s: %s\n", condition ? "PASS" : "FAIL", name);
    if (!condition) ++failures;
}
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::string path = std::string(argv[1]) + "/audio.conf";
    KiddosAudio::SettingsStore store(path);
    KiddosAudio::Settings settings;

    check("missing policy creates conservative defaults",
          store.ensure(settings) && settings.volume == 25 &&
          settings.maximum == 40 && !settings.muted);
    check("default policy is private", [&]() {
        struct stat info{};
        return stat(path.c_str(), &info) == 0 &&
               (info.st_mode & 0777) == 0600;
    }());

    check("runtime mute state persists without changing the cap",
          store.saveRuntimeState(30, true, settings) &&
          settings.volume == 30 && settings.maximum == 40 && settings.muted);
    check("lowering parent cap clamps remembered level",
          store.setMaximum(20, settings) && settings.maximum == 20 &&
          settings.volume == 20 && settings.muted);
    check("policy survives reload",
          store.load(settings) && settings.maximum == 20 &&
          settings.volume == 20 && settings.muted);

    {
        std::ofstream malformed(path, std::ios::trunc);
        malformed << "volume=not-a-number\n";
    }
    check("malformed existing settings fail closed",
          !store.ensure(settings));
    std::ifstream input(path);
    std::string line;
    std::getline(input, line);
    check("malformed existing settings are not overwritten",
          line == "volume=not-a-number");
    return failures == 0 ? 0 : 1;
}
