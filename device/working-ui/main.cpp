// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "app/Application.hpp"
#include "app/ShutdownSignal.hpp"

#include <csignal>
#include <cstdio>
#include <cstring>

#ifndef KIDDOS_VERSION
#define KIDDOS_VERSION "unknown"
#endif

int main(int argc, char** argv) {
    if (argc == 2 && std::strcmp(argv[1], "--version") == 0) {
        std::printf("KiddOS %s\n", KIDDOS_VERSION);
        return 0;
    }

    struct sigaction terminationAction {};
    terminationAction.sa_handler = KiddosApp::recordTerminationSignal;
    sigemptyset(&terminationAction.sa_mask);
    if (sigaction(SIGTERM, &terminationAction, nullptr) != 0 ||
        sigaction(SIGINT, &terminationAction, nullptr) != 0) {
        std::perror("KiddOS: could not install shutdown signal handlers");
        return 1;
    }

    Application application;
    return application.run();
}
