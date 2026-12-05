// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <chrono>

namespace KiddosInput {

class MusicStartGate {
public:
    using Clock = std::chrono::steady_clock;
    static constexpr auto kChordGrace = std::chrono::milliseconds(180);

    void request(Clock::time_point now) {
        pending_ = true;
        deadline_ = now + kChordGrace;
    }

    void cancel() noexcept { pending_ = false; }

    bool consumeIfReady(Clock::time_point now) noexcept {
        if (!pending_ || now < deadline_) return false;
        pending_ = false;
        return true;
    }

private:
    bool pending_ = false;
    Clock::time_point deadline_{};
};

}  // namespace KiddosInput
