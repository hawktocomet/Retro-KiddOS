// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <chrono>

namespace KiddosInput {

class PocketChordInputGate {
public:
    void setLocked(bool locked) noexcept {
        if (locked_ == locked)
            return;
        locked_ = locked;
        if (locked_)
            discardFirstUnlockedPoll_ = false;
        else
            discardFirstUnlockedPoll_ = true;
    }

    bool shouldDiscardEvents(bool musicScreenActive) noexcept {
        if (locked_ || !musicScreenActive)
            return true;
        if (discardFirstUnlockedPoll_) {
            discardFirstUnlockedPoll_ = false;
            return true;
        }
        return false;
    }

    bool locked() const noexcept { return locked_; }

private:
    bool locked_ = false;
    bool discardFirstUnlockedPoll_ = false;
};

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
