// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <linux/input.h>

#include <algorithm>
#include <chrono>
#include <string>

namespace KiddosInput {

struct SelectHoldOverlayState {
    bool visible = false;
    unsigned percent = 0;
};

// A Select key already held across Pocket Mode must be released before a
// later press can begin a new Home hold.
class SelectHoldEventGate {
public:
    void update(bool enabled, bool selectDown) noexcept {
        if (!enabled) {
            ignoreUntilRelease_ = selectDown;
        } else if (ignoreUntilRelease_ && !selectDown) {
            ignoreUntilRelease_ = false;
        }
    }

    bool ignoreEvent(int value) noexcept {
        if (!ignoreUntilRelease_) return false;
        if (value == 0) ignoreUntilRelease_ = false;
        return true;
    }

    bool waitingForRelease() const noexcept { return ignoreUntilRelease_; }

private:
    bool ignoreUntilRelease_ = false;
};

class SelectHoldPolicy {
public:
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;

    static constexpr int selectEventCode = BTN_TRIGGER_HAPPY1;
    static constexpr auto holdDuration = std::chrono::milliseconds(2000);
    static constexpr auto overlayActivationDelay =
        std::chrono::milliseconds(300);

    void reset() noexcept {
        selectDown_ = false;
        triggered_ = false;
        pressedAt_ = TimePoint{};
    }

    void observeEvent(const input_event& event, TimePoint now) noexcept {
        if (event.type != EV_KEY || event.code != selectEventCode)
            return;
        if (event.value == 1) {
            if (!selectDown_) {
                selectDown_ = true;
                triggered_ = false;
                pressedAt_ = now;
            }
        } else if (event.value == 0) {
            selectDown_ = false;
            triggered_ = false;
            pressedAt_ = TimePoint{};
        }
        // Ignore kernel repeats: they neither restart nor rearm the hold.
    }

    bool pollHomeRequest(TimePoint now, bool enabled = true) noexcept {
        if (!enabled) {
            reset();
            return false;
        }
        if (!selectDown_ || triggered_ || now - pressedAt_ < holdDuration)
            return false;
        triggered_ = true;
        return true;
    }

    bool selectDown() const noexcept { return selectDown_; }
    bool triggered() const noexcept { return triggered_; }

    bool overlayActive(TimePoint now) const noexcept {
        return selectDown_ && !triggered_ && now >= pressedAt_ &&
            now - pressedAt_ >= overlayActivationDelay;
    }

    unsigned progressPercent(TimePoint now) const noexcept {
        if (!selectDown_ || now <= pressedAt_) return 0;
        const auto elapsed = now - pressedAt_;
        if (elapsed >= holdDuration) return 100;
        return static_cast<unsigned>(
            std::chrono::duration_cast<std::chrono::milliseconds>(elapsed)
                .count() * 100 / holdDuration.count());
    }

    // Shared presentation state keeps every screen on the same activation
    // delay, release cancellation, and progress reset behavior.
    SelectHoldOverlayState overlayState(TimePoint now,
                                       bool enabled = true) const noexcept {
        if (!enabled) return {};
        const bool visible = overlayActive(now);
        return {visible, visible ? progressPercent(now) : 0U};
    }

private:
    bool selectDown_ = false;
    bool triggered_ = false;
    TimePoint pressedAt_{};
};

inline std::string selectHoldProgressMessage(unsigned percent) {
    percent = std::min(percent, 100U);
    const unsigned filled = (percent + 9U) / 10U;
    std::string message = "HOLD SELECT FOR HOME  [";
    message.append(filled, '#');
    message.append(10U - filled, '-');
    message.push_back(']');
    return message;
}

} // namespace KiddosInput
