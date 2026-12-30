// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "app/Application.hpp"
#include "app/ShutdownSignal.hpp"

#include <csignal>
#include <cstdio>
#include <cstring>
#include <time.h>

#ifndef KIDDOS_VERSION
#define KIDDOS_VERSION "unknown"
#endif

namespace {

void logProcessTiming(const char* phase) {
    timespec now{};
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) return;
    const long long milliseconds = static_cast<long long>(now.tv_sec) * 1000LL +
        static_cast<long long>(now.tv_nsec / 1000000L);
    std::fprintf(stderr,
        "KiddOS: boot-timing phase=%s monotonic_ms=%lld\n",
        phase, milliseconds);
}

} // namespace

int main(int argc, char** argv) {
    if (argc == 2 && std::strcmp(argv[1], "--version") == 0) {
        std::printf("KiddOS %s\n", KIDDOS_VERSION);
        return 0;
    }

    logProcessTiming("main-entry");
    struct sigaction terminationAction {};
    terminationAction.sa_handler = KiddosApp::recordTerminationSignal;
    sigemptyset(&terminationAction.sa_mask);
    if (sigaction(SIGTERM, &terminationAction, nullptr) != 0 ||
        sigaction(SIGINT, &terminationAction, nullptr) != 0) {
        std::perror("KiddOS: could not install shutdown signal handlers");
        return 1;
    }

    Application application;
    logProcessTiming("application-object-ready");
    return application.run();
}
