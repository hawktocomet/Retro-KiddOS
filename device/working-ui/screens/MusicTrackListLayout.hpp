// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <algorithm>
#include <cmath>

namespace KiddosUI {

struct MusicTrackListLayout {
    // These match Parent Center's accepted five-row artwork list geometry.
    static constexpr int visibleRows = 5;
    static constexpr int cacheRows = 6;
    static constexpr int rowTop = 204;
    static constexpr int rowHeight = 78;
    static constexpr int rowStep = 86;
    static constexpr int thumbnailSize = 66;
    static constexpr int viewportTop = 200;
    static constexpr int viewportBottom = rowTop + visibleRows * rowStep;
    static constexpr int scrollDurationMs = 130;
};

inline void keepMusicTrackVisible(int selected, int count, int& scroll) {
    if (count <= 0) {
        selected = 0;
        scroll = 0;
        return;
    }
    selected = std::clamp(selected, 0, count - 1);
    scroll = std::clamp(scroll, 0,
        std::max(0, count - MusicTrackListLayout::visibleRows));
    if (selected < scroll) scroll = selected;
    if (selected >= scroll + MusicTrackListLayout::visibleRows)
        scroll = selected - MusicTrackListLayout::visibleRows + 1;
}

class MusicTrackListScroll {
public:
    void snapTo(int target, unsigned now) {
        from_ = static_cast<float>(std::max(0, target));
        target_ = std::max(0, target);
        startedAt_ = now;
        initialized_ = true;
    }

    void transitionTo(int target, unsigned now) {
        target = std::max(0, target);
        if (!initialized_ || target == target_) {
            if (!initialized_) snapTo(target, now);
            return;
        }
        from_ = position(now);
        if (std::abs(static_cast<float>(target) - from_) >
            MusicTrackListLayout::visibleRows) {
            snapTo(target, now);
            return;
        }
        target_ = target;
        startedAt_ = now;
    }

    float position(unsigned now) const {
        if (!initialized_) return 0.0f;
        const unsigned elapsed = now - startedAt_;
        const float t = std::min(1.0f,
            static_cast<float>(elapsed) /
                MusicTrackListLayout::scrollDurationMs);
        const float eased = t * t * (3.0f - 2.0f * t);
        return from_ + (target_ - from_) * eased;
    }

    int target() const { return target_; }

    int cacheStart(unsigned now) const {
        if (!initialized_) return 0;
        const float current = position(now);
        return static_cast<int>(std::floor(std::min(
            current, static_cast<float>(target_))));
    }

private:
    float from_ = 0.0f;
    int target_ = 0;
    unsigned startedAt_ = 0;
    bool initialized_ = false;
};

} // namespace KiddosUI
