// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <chrono>

namespace KiddosInput {

class DoubleChordPolicy {
public:
    using Clock = std::chrono::steady_clock;

    bool update(bool selectDown, bool startDown, Clock::time_point now) {
        const bool chordDown = selectDown && startDown;

        if (!chordDown) {
            if (!selectDown && !startDown)
                latched_ = false;
            return false;
        }

        if (latched_)
            return false;

        latched_ = true;

        if (haveFirstChord_ &&
            now - firstChord_ <= std::chrono::milliseconds(1500)) {
            haveFirstChord_ = false;
            return true;
        }

        firstChord_ = now;
        haveFirstChord_ = true;
        return false;
    }

private:
    bool latched_ = false;
    bool haveFirstChord_ = false;
    Clock::time_point firstChord_{};
};

}  // namespace KiddosInput
