// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "../../shared/HardwareControlProtocol.hpp"
#include <algorithm>
#include <chrono>
#include <optional>
#include <string>

namespace KiddosUI {
inline constexpr auto kSystemControlOverlayDuration = std::chrono::milliseconds(1300);

struct SystemControlCard {
    KiddosControl::EventKind kind;
    unsigned percent;
    bool muted;
    unsigned fillPercent() const noexcept { return muted ? 0U : percent; }
    std::string label() const {
        if (muted) return "MUTED";
        return std::string(kind == KiddosControl::EventKind::Audio
            ? "VOLUME " : "BRIGHTNESS ") + std::to_string(percent) + "%";
    }
    std::string fallbackLabel() const {
        const unsigned filled = (fillPercent() + 5U) / 10U;
        return label() + " [" + std::string(filled, '=') +
            std::string(10U - filled, '-') + "]";
    }
};

class SystemControlOverlay {
public:
    using Clock = std::chrono::steady_clock;
    bool update(const KiddosControl::Event& event, Clock::time_point now) {
        if (event.kind != KiddosControl::EventKind::Audio &&
            event.kind != KiddosControl::EventKind::Brightness) return false;
        card_ = SystemControlCard{event.kind,
            static_cast<unsigned>(std::clamp(event.value, 0, 100)),
            event.kind == KiddosControl::EventKind::Audio && event.muted};
        expires_ = now + kSystemControlOverlayDuration;
        return true;
    }
    const SystemControlCard* current(Clock::time_point now,
                                     bool selectHoldActive = false) const {
        return card_ && now < expires_ && !selectHoldActive ? &*card_ : nullptr;
    }
    void clear() { card_.reset(); }
private:
    std::optional<SystemControlCard> card_;
    Clock::time_point expires_{};
};
} // namespace KiddosUI
