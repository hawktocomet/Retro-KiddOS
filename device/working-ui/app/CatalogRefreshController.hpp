// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <cstdint>
#include <string>
#include <sys/stat.h>

namespace KiddosApp {

class CatalogRefreshController {
public:
    explicit CatalogRefreshController(
        std::string slotsPath = "/storage/.config/kiddos/slots.conf",
        std::uint32_t initialTick = 0);

    // Returns true only when a changed catalog was successfully reloaded.
    bool poll(std::uint32_t now);

    // Re-arm after SDL is recreated without forgetting the observed files.
    void resume(std::uint32_t now) { lastPoll_ = now; }

private:
    std::string slotsPath_;
    std::string experiencePath_;
    struct stat lastSlotsStat_ {};
    struct stat lastExperienceStat_ {};
    bool haveSlotsStat_ = false;
    bool haveExperienceStat_ = false;
    std::uint32_t lastPoll_ = 0;
};

} // namespace KiddosApp
