// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <chrono>
#include <cstdint>

namespace KiddosControl {

class HomeGesturePolicy {
public:
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;
    static constexpr auto kHoldThreshold = std::chrono::milliseconds(1000);
    static constexpr auto kDirectionSettle = std::chrono::milliseconds(250);
    static constexpr std::uint16_t kBrightnessInward = 312;
    static constexpr std::uint16_t kBrightnessUp = 708;
    static constexpr std::uint16_t kBrightnessDown = 709;

    void reset() noexcept {
        pressed_ = false;
        pending_ = false;
        canceled_ = false;
        haveDirection_ = false;
        pressedAt_ = TimePoint{};
        dueAt_ = TimePoint{};
        lastDirection_ = TimePoint{};
    }

    bool observe(std::uint16_t code, int value, TimePoint now) noexcept {
        if (code == kBrightnessInward) {
            if (value == 1 && !pressed_) {
                pressed_ = true;
                canceled_ = haveDirection_ &&
                    now - lastDirection_ < kDirectionSettle;
                pending_ = false;
                pressedAt_ = now;
            } else if (value == 0 && pressed_) {
                pressed_ = false;
                if (now - pressedAt_ >= kHoldThreshold && !canceled_) {
                    pending_ = true;
                    dueAt_ = now + kDirectionSettle;
                } else {
                    pending_ = false;
                }
            }
            // Kernel repeat (value 2) intentionally does not affect state.
            return false;
        }

        if (code == kBrightnessUp || code == kBrightnessDown) {
            const bool suppress = value != 0 && (pressed_ || pending_);
            if (value != 0) {
                lastDirection_ = now;
                haveDirection_ = true;
            }
            if (value != 0 && (pressed_ || pending_)) {
                canceled_ = true;
                pending_ = false;
            }
            // The inward rocker is known to emit a coupled Up event on this
            // device. Consume directions during the hold/settle window so
            // that the Home gesture cannot also alter brightness.
            return suppress;
        }
        return false;
    }

    bool poll(TimePoint now) noexcept {
        if (!pending_ || now < dueAt_)
            return false;
        pending_ = false;
        pressed_ = false;
        const bool accepted = !canceled_;
        canceled_ = false;
        return accepted;
    }

    bool pressed() const noexcept { return pressed_; }
    bool pending() const noexcept { return pending_; }

private:
    bool pressed_ = false;
    bool pending_ = false;
    bool canceled_ = false;
    TimePoint pressedAt_{};
    TimePoint dueAt_{};
    TimePoint lastDirection_{};
    bool haveDirection_ = false;
};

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

}  // namespace KiddosControl
