// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <algorithm>

namespace KiddosUI {

inline constexpr int kSelectHoldOverlayCanvasSize = 720;
inline constexpr int kSelectHoldOverlayWidth = 208;
inline constexpr int kSelectHoldOverlayHeight = 54;
inline constexpr int kSelectHoldOverlayX =
    (kSelectHoldOverlayCanvasSize - kSelectHoldOverlayWidth) / 2;
inline constexpr int kSelectHoldOverlayY = 408;
inline constexpr int kSelectHoldOverlayRadius = 12;
inline constexpr int kSelectHoldOverlayBarX = 28;
inline constexpr int kSelectHoldOverlayBarY = 36;
inline constexpr int kSelectHoldOverlayBarWidth = 152;
inline constexpr int kSelectHoldOverlayBarHeight = 7;
inline constexpr int kSelectHoldOverlayBarRadius = 3;
inline constexpr const char* kSelectHoldOverlayLabel =
    "HOLD SELECT FOR HOME";
inline constexpr unsigned kSelectHoldOverlayFramePercent = 10;
// Page zero is the bezel-only frame; pages 1-11 represent progress from
// 0% through 100%. This bounds a reset from any visible page to at most
// eleven acknowledged RetroArch frame advances.
inline constexpr unsigned kSelectHoldOverlayFrameCount = 12;
// Blue's RetroArch 1.20 coalesces relative OVERLAY_NEXT commands when they
// arrive faster than the rendered overlay ring advances. Target framebuffer
// probes verified one transition at a time with a 50 ms interval.
inline constexpr unsigned kSelectHoldOverlayUpdateMilliseconds = 50;
inline constexpr unsigned kSelectHoldOverlayMaxResetMilliseconds =
    (kSelectHoldOverlayFrameCount - 1) *
    kSelectHoldOverlayUpdateMilliseconds;

inline constexpr unsigned char systemOverlayTrackChannel(
    unsigned char panel, unsigned char text) noexcept {
    return static_cast<unsigned char>((4U * panel + text) / 5U);
}

inline constexpr unsigned selectHoldOverlayFillWidth(unsigned percent) {
    return static_cast<unsigned>(kSelectHoldOverlayBarWidth) *
        std::min(percent, 100U) / 100U;
}

inline constexpr unsigned selectHoldOverlayFrame(unsigned percent) {
    return 1U + std::min(percent, 100U) /
        kSelectHoldOverlayFramePercent;
}

inline constexpr unsigned selectHoldOverlayPage(unsigned percent,
                                                bool visible) {
    return visible ? selectHoldOverlayFrame(percent) : 0U;
}

inline constexpr unsigned selectHoldOverlayNextPage(unsigned currentPage) {
    return (currentPage + 1U) % kSelectHoldOverlayFrameCount;
}

class SelectHoldOverlaySequence {
public:
    void requestPage(unsigned page) noexcept {
        targetPage_ = std::min(page, kSelectHoldOverlayFrameCount - 1U);
    }

    bool needsAdvance() const noexcept {
        return currentPage_ != targetPage_;
    }

    unsigned nextPage() const noexcept {
        return selectHoldOverlayNextPage(currentPage_);
    }

    void recordAdvance() noexcept {
        if (needsAdvance()) currentPage_ = nextPage();
    }

    bool updateHoldVisibility(bool activationElapsed) noexcept {
        if (!activationElapsed) {
            holdProgressActive_ = false;
            return false;
        }
        if (!holdProgressActive_ && atBasePage())
            holdProgressActive_ = true;
        return holdProgressActive_;
    }

    unsigned currentPage() const noexcept { return currentPage_; }
    unsigned targetPage() const noexcept { return targetPage_; }
    bool atBasePage() const noexcept {
        return currentPage_ == 0 && targetPage_ == 0;
    }

private:
    unsigned currentPage_ = 0;
    unsigned targetPage_ = 0;
    bool holdProgressActive_ = false;
};

} // namespace KiddosUI
