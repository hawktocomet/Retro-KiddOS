// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../ui/HomeHeaderLayout.hpp"

#include <cassert>
#include <cstdlib>
#include <ctime>

int main(int argc, char** argv) {
    assert(argc == 2);
    setenv("TZ", "UTC", 1);
    tzset();

    std::tm afternoon{};
    afternoon.tm_year = 126;
    afternoon.tm_mon = 11;
    afternoon.tm_mday = 9;
    afternoon.tm_hour = 15;
    afternoon.tm_min = 39;
    const auto pm = KiddosUI::HomeHeaderLayout::formatLocalClock(
        std::mktime(&afternoon));
    assert(pm.time == "3:39");
    assert(pm.period == "PM");

    std::tm midnight{};
    midnight.tm_year = 126;
    midnight.tm_mon = 11;
    midnight.tm_mday = 10;
    midnight.tm_hour = 0;
    midnight.tm_min = 5;
    const auto am = KiddosUI::HomeHeaderLayout::formatLocalClock(
        std::mktime(&midnight));
    assert(am.time == "12:05");
    assert(am.period == "AM");

    std::tm householdInstant{};
    householdInstant.tm_year = 126;
    householdInstant.tm_mon = 11;
    householdInstant.tm_mday = 9;
    householdInstant.tm_hour = 22;
    householdInstant.tm_min = 13;
    const std::time_t utcEpoch = std::mktime(&householdInstant);
    assert(KiddosUI::HomeHeaderLayout::configureTimezoneFromFile(argv[1]));
    const auto eastern = KiddosUI::HomeHeaderLayout::formatLocalClock(utcEpoch);
    assert(eastern.time == "5:13");
    assert(eastern.period == "PM");

    using namespace KiddosUI::HomeHeaderLayout;
    static_assert(badgeWidth * 1 == badgeHeight * 3,
                  "approved 3:1 badge aspect ratio must be preserved");
    static_assert(badgeY + badgeHeight <= 92,
                  "Home header must remain above the existing tile grid");
    static_assert(clockCenterX == 360,
                  "Home clock remains horizontally centered");
    static_assert(wifiIconX + 23 + 8 <=
                      statusTextCenterX - statusTextMaximumWidth / 2,
                  "Wi-Fi status label must clear its icon");
    static_assert(statusTextCenterX + statusTextMaximumWidth / 2 <= width,
                  "Wi-Fi status label must remain inside the screen");
    return 0;
}
