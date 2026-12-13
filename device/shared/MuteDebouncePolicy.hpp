// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <chrono>

namespace KiddosControl {

class MuteDebouncePolicy {
public:
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;
    static constexpr auto kDebounce = std::chrono::milliseconds(300);

    bool acceptPress(TimePoint now) noexcept {
        if (haveLast_ && now - last_ < kDebounce)
            return false;
        haveLast_ = true;
        last_ = now;
        return true;
    }

private:
    bool haveLast_ = false;
    TimePoint last_{};
};

} // namespace KiddosControl
