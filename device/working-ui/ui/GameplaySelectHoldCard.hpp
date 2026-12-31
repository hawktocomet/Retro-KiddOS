// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <algorithm>

namespace KiddosUI {

enum class GameplaySelectHoldCardAction { None, Publish, Clear };

// The RetroArch preload card has no page-transition latency. Publish only
// meaningful fill changes and unlink it on the first released-input update.
class GameplaySelectHoldCardState {
public:
    GameplaySelectHoldCardAction update(bool active,
                                         unsigned progress) noexcept {
        if (!active) {
            if (!visible_) return GameplaySelectHoldCardAction::None;
            visible_ = false;
            lastPercent_ = 0;
            return GameplaySelectHoldCardAction::Clear;
        }

        const unsigned bounded = std::min(progress, 100U);
        const unsigned bucket = bounded == 100U
            ? 100U : (bounded / 5U) * 5U;
        if (visible_ && bucket == lastPercent_)
            return GameplaySelectHoldCardAction::None;
        visible_ = true;
        lastPercent_ = bucket;
        return GameplaySelectHoldCardAction::Publish;
    }

    bool visible() const noexcept { return visible_; }
    unsigned percent() const noexcept { return lastPercent_; }

private:
    bool visible_ = false;
    unsigned lastPercent_ = 0;
};

} // namespace KiddosUI
