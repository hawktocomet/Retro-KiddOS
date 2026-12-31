// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <ctime>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <unistd.h>

namespace KiddosUI {
namespace HomeHeaderLayout {

constexpr int width = 720;
constexpr int badgeX = 8;
constexpr int badgeY = 0;
constexpr int badgeWidth = 276;
constexpr int badgeHeight = 92;
constexpr int clockCenterX = width / 2;
constexpr int clockY = 12;
constexpr int clockPeriodY = 55;
constexpr int firstSeparatorX = 454;
constexpr int secondSeparatorX = 580;
constexpr int separatorTop = 15;
constexpr int separatorBottom = 76;
constexpr int moveIconX = 470;
constexpr int hintIconSize = 30;
constexpr int moveRowY = 14;
constexpr int selectRowY = 50;
constexpr int hintTextX = 508;
// The compact status label is centered near the right edge. Keep the Wi-Fi
// glyph left of its widest label so "Connected" and retry states cannot
// collide with the icon.
constexpr int wifiIconX = 584;
constexpr int wifiIconY = 16;
constexpr int wifiIconWidth = 23;
constexpr int statusTextMaximumWidth = 100;
constexpr int batteryIconX = 603;
constexpr int batteryIconY = 53;
constexpr int statusTextCenterX = 668;
constexpr int wifiTextY = 15;
constexpr int batteryTextY = 50;

struct ClockText {
    std::string time;
    std::string period;
};

inline bool configureTimezoneFromFile(const std::string& path) {
    std::ifstream input(path);
    std::string zone;
    if (!input || !std::getline(input, zone) || zone.empty() ||
        zone.size() > 64 || zone.find("..") != std::string::npos)
        return false;
    std::string extra;
    if (std::getline(input, extra) && !extra.empty()) return false;
    for (const unsigned char character : zone) {
        if (!(character >= 'a' && character <= 'z') &&
            !(character >= 'A' && character <= 'Z') &&
            !(character >= '0' && character <= '9') &&
            character != '_' && character != '-' && character != '+' &&
            character != '/')
            return false;
    }
    const std::string zoneFile = "/usr/share/zoneinfo/" + zone;
    if (access(zoneFile.c_str(), R_OK) != 0 ||
        setenv("TZ", zone.c_str(), 1) != 0)
        return false;
    tzset();
    return true;
}

inline ClockText formatLocalClock(std::time_t value) {
    std::tm local{};
    if (!localtime_r(&value, &local)) return {"--:--", "--"};

    const int hour = local.tm_hour % 12 == 0 ? 12 : local.tm_hour % 12;
    char time[8];
    std::snprintf(time, sizeof(time), "%d:%02d", hour, local.tm_min);
    return {time, local.tm_hour < 12 ? "AM" : "PM"};
}

} // namespace HomeHeaderLayout
} // namespace KiddosUI
