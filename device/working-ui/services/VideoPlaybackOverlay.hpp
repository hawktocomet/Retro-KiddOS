// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <linux/input.h>
#include "DisplayScaling.hpp"
#include "MpvDisplayScaling.hpp"
#include "../ui/SelectHoldOverlaySpec.hpp"
#include "../ui/SystemControlOverlay.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

namespace KiddosServices {

using VideoPresentation = KiddosDisplay::Scaling;

using VideoPresentationProperties = MpvDisplayScalingProperties;

struct VideoOverlayMetadata {
    std::string title;
    std::string subtitle;
    std::string artworkPath;
    std::string kind;
};

struct VideoOverlayColor {
    unsigned char r;
    unsigned char g;
    unsigned char b;
};

struct VideoOverlayPalette {
    VideoOverlayColor background{12, 18, 42};
    VideoOverlayColor panel{28, 38, 68};
    VideoOverlayColor accent{80, 190, 255};
    VideoOverlayColor text{245, 248, 255};
    VideoOverlayColor muted{155, 177, 215};
};

template <typename ThemeColor>
inline VideoOverlayColor videoOverlayColorFromTheme(const ThemeColor& color) {
    return {color.r, color.g, color.b};
}

template <typename ThemePalette>
inline VideoOverlayPalette videoOverlayPaletteFromTheme(
    const ThemePalette& palette) {
    return {
        videoOverlayColorFromTheme(palette.background),
        videoOverlayColorFromTheme(palette.panel),
        videoOverlayColorFromTheme(palette.accent),
        videoOverlayColorFromTheme(palette.text),
        videoOverlayColorFromTheme(palette.muted),
    };
}

struct VideoOverlayState {
    VideoOverlayMetadata metadata;
    VideoOverlayPalette palette;
    bool artworkAvailable = false;
    double positionSeconds = 0.0;
    double durationSeconds = 0.0;
    bool hasPosition = false;
    bool hasDuration = false;
    bool paused = false;
    bool seeking = false;
    bool selectHoldActive = false;
    unsigned selectHoldPercent = 0;
    int playlistPosition = -1;
    VideoPresentation presentation = VideoPresentation::Fit;
    int batteryPercent = -1;
    bool batteryExternalPower = false;
    std::string transientNotice;
};

inline constexpr auto kVideoOverlayIdleTimeout = std::chrono::seconds(3);
inline constexpr auto kVideoOverlayFadeDuration = std::chrono::milliseconds(250);
inline constexpr int kVideoOverlayArtworkWidth = 132;
inline constexpr int kVideoOverlayArtworkHeight = 132;
inline constexpr int kVideoOverlayArtworkX = 34;
inline constexpr int kVideoOverlayArtworkY = 510;
inline constexpr int kVideoOverlayArtworkPadding = 6;
inline constexpr int kVideoOverlayArtworkRadius = 14;
inline constexpr int kVideoOverlayPosterRadius = 9;
inline constexpr int kVideoOverlayPresentationIconWidth = 24;
inline constexpr int kVideoOverlayPresentationIconHeight = 24;
inline constexpr int kVideoOverlayPresentationIconX = 582;
inline constexpr int kVideoOverlayPresentationIconY = 492;

inline const char* videoPresentationLabel(VideoPresentation presentation) {
    return presentation == VideoPresentation::Stretch ? "STRETCH" : "FIT";
}

inline VideoPresentation nextVideoPresentation(VideoPresentation mode) {
    return mode == VideoPresentation::Fit
        ? VideoPresentation::Stretch : VideoPresentation::Fit;
}

inline constexpr VideoPresentationProperties videoPresentationProperties(
    VideoPresentation presentation) {
    return mpvDisplayScalingProperties(presentation);
}

class VideoPresentationButton {
public:
    explicit VideoPresentationButton(
        VideoPresentation initial = VideoPresentation::Fit)
        : mode_(initial) {}

    bool handleEvent(const input_event& event) {
        if (event.type != EV_KEY || event.code != BTN_NORTH)
            return false;
        if (event.value == 0) {
            down_ = false;
            return false;
        }
        if (event.value != 1 || down_)
            return false;
        down_ = true;
        mode_ = nextVideoPresentation(mode_);
        return true;
    }

    VideoPresentation mode() const { return mode_; }

private:
    bool down_ = false;
    VideoPresentation mode_ = VideoPresentation::Fit;
};

inline std::string formatVideoTime(double seconds) {
    if (!std::isfinite(seconds) || seconds < 0.0)
        return "--:--";
    const auto total = static_cast<long long>(seconds);
    const long long hours = total / 3600;
    const long long minutes = (total / 60) % 60;
    const long long remainder = total % 60;
    char buffer[32];
    if (hours > 0)
        std::snprintf(buffer, sizeof(buffer), "%lld:%02lld:%02lld",
                      hours, minutes, remainder);
    else
        std::snprintf(buffer, sizeof(buffer), "%lld:%02lld",
                      total / 60, remainder);
    return buffer;
}

inline std::string escapeAssText(const std::string& input) {
    std::string escaped;
    escaped.reserve(input.size());
    for (char character : input) {
        if (character == '\r' || character == '\n' || character == '\t') {
            escaped.push_back(' ');
        } else if (character == '{' || character == '}') {
            escaped.push_back('\\');
            escaped.push_back(character);
        } else if (character == '\\') {
            escaped.append("\\\\");
        } else {
            escaped.push_back(character);
        }
    }
    return escaped;
}

inline std::string fitVideoLabel(const std::string& input,
                                 std::size_t maximumCodepoints) {
    std::size_t count = 0;
    std::size_t bytes = 0;
    while (bytes < input.size() && count < maximumCodepoints) {
        const unsigned char first = static_cast<unsigned char>(input[bytes]);
        std::size_t width = first < 0x80 ? 1 :
            ((first & 0xe0) == 0xc0 ? 2 :
             ((first & 0xf0) == 0xe0 ? 3 : 4));
        if (bytes + width > input.size()) width = 1;
        bytes += width;
        ++count;
    }
    if (bytes >= input.size())
        return input;
    return input.substr(0, bytes) + "...";
}

inline std::string videoOverlayAssColor(VideoOverlayColor color) {
    char buffer[7];
    // ASS colors are stored in BGR order, while KiddOS theme colors are RGB.
    std::snprintf(buffer, sizeof(buffer), "%02X%02X%02X",
                  color.b, color.g, color.r);
    return buffer;
}

inline std::string videoOverlayRoundedRectPath(int x, int y, int width,
                                                int height, int radius) {
    const int r = std::clamp(radius, 0, std::min(width, height) / 2);
    if (r == 0) {
        return "m " + std::to_string(x) + " " + std::to_string(y) +
            " l " + std::to_string(x + width) + " " + std::to_string(y) +
            " " + std::to_string(x + width) + " " + std::to_string(y + height) +
            " " + std::to_string(x) + " " + std::to_string(y + height) + " c";
    }
    const int right = x + width;
    const int bottom = y + height;
    const int bend = std::max(1, r * 3 / 5);
    return "m " + std::to_string(x + r) + " " + std::to_string(y) +
        " l " + std::to_string(right - r) + " " + std::to_string(y) +
        " b " + std::to_string(right - r + bend) + " " + std::to_string(y) +
        " " + std::to_string(right) + " " + std::to_string(y + r - bend) +
        " " + std::to_string(right) + " " + std::to_string(y + r) +
        " l " + std::to_string(right) + " " + std::to_string(bottom - r) +
        " b " + std::to_string(right) + " " + std::to_string(bottom - r + bend) +
        " " + std::to_string(right - r + bend) + " " + std::to_string(bottom) +
        " " + std::to_string(right - r) + " " + std::to_string(bottom) +
        " l " + std::to_string(x + r) + " " + std::to_string(bottom) +
        " b " + std::to_string(x + r - bend) + " " + std::to_string(bottom) +
        " " + std::to_string(x) + " " + std::to_string(bottom - r + bend) +
        " " + std::to_string(x) + " " + std::to_string(bottom - r) +
        " l " + std::to_string(x) + " " + std::to_string(y + r) +
        " b " + std::to_string(x) + " " + std::to_string(y + r - bend) +
        " " + std::to_string(x + r - bend) + " " + std::to_string(y) +
        " " + std::to_string(x + r) + " " + std::to_string(y) + " c";
}

// Independent MPV OSD layer: hardware feedback must not reveal the video
// transport or inherit its fade animation.
inline std::vector<std::string> renderSystemControlAss(
    const KiddosUI::SystemControlCard& card, const VideoOverlayPalette& palette) {
    using namespace KiddosUI;
    const auto panel = videoOverlayAssColor(palette.panel);
    const auto accent = videoOverlayAssColor(palette.accent);
    const auto primary = videoOverlayAssColor(palette.text);
    const auto track = videoOverlayAssColor({
        systemOverlayTrackChannel(palette.panel.r, palette.text.r),
        systemOverlayTrackChannel(palette.panel.g, palette.text.g),
        systemOverlayTrackChannel(palette.panel.b, palette.text.b)});
    std::vector<std::string> events;
    const auto shape = [&](const std::string& color, const char* alpha,
                           const std::string& path) {
        events.push_back(std::string("{\\an7\\pos(0,0)\\q2\\bord0\\shad0\\p1\\1c&H") +
            color + "&\\1a&H" + alpha + "&}" + path + "{\\p0}");
    };
    shape(panel, "0F", videoOverlayRoundedRectPath(
        kSelectHoldOverlayX, kSelectHoldOverlayY,
        kSelectHoldOverlayWidth, kSelectHoldOverlayHeight,
        kSelectHoldOverlayRadius));
    events.push_back("{\\an5\\pos(360,424)\\fnCabin\\fs17\\1c&H" +
        primary + "&\\alpha&H00&\\bord0\\shad0}" + escapeAssText(card.label()));
    const int x = kSelectHoldOverlayX + kSelectHoldOverlayBarX;
    const int y = kSelectHoldOverlayY + kSelectHoldOverlayBarY;
    shape(track, "00", videoOverlayRoundedRectPath(x, y,
        kSelectHoldOverlayBarWidth, kSelectHoldOverlayBarHeight,
        kSelectHoldOverlayBarRadius));
    const int fill = static_cast<int>(selectHoldOverlayFillWidth(card.fillPercent()));
    if (fill > 0)
        shape(accent, "00", videoOverlayRoundedRectPath(x, y, fill,
            kSelectHoldOverlayBarHeight,
            std::min(kSelectHoldOverlayBarRadius, fill / 2)));
    return events;
}

inline std::vector<std::string> renderVideoOverlayAss(
    const VideoOverlayState& state, double opacity = 1.0) {
    opacity = std::clamp(opacity, 0.0, 1.0);
    const auto transparency = [opacity](int visibleTransparency) {
        const int alpha = static_cast<int>(std::lround(
            visibleTransparency + (255 - visibleTransparency) *
                (1.0 - opacity)));
        char buffer[8];
        std::snprintf(buffer, sizeof(buffer), "%02X", alpha);
        return std::string(buffer);
    };
    const double ratio = state.hasDuration && state.durationSeconds > 0.0
        ? std::clamp(state.positionSeconds / state.durationSeconds, 0.0, 1.0)
        : 0.0;
    constexpr int progressX = 184;
    constexpr int progressY = 634;
    constexpr int progressWidth = 476;
    constexpr int progressHeight = 8;
    const int fill = static_cast<int>(std::lround(progressWidth * ratio));
    const auto& palette = state.palette;
    const std::string background = videoOverlayAssColor(palette.background);
    const std::string panel = videoOverlayAssColor(palette.panel);
    const std::string accent = videoOverlayAssColor(palette.accent);
    const std::string primaryText = videoOverlayAssColor(palette.text);
    const std::string secondaryText = videoOverlayAssColor(palette.muted);
    const std::string title = escapeAssText(
        fitVideoLabel(state.metadata.title, 28));
    const std::string subtitle = escapeAssText(
        fitVideoLabel(state.metadata.subtitle, 38));
    const std::string elapsed = formatVideoTime(
        state.hasPosition ? state.positionSeconds : -1.0);
    const std::string duration = formatVideoTime(
        state.hasDuration ? state.durationSeconds : -1.0);
    const std::string mode = videoPresentationLabel(state.presentation);

    std::vector<std::string> events;
    events.reserve(30);
    const auto shape = [&](const std::string& color, int visibleTransparency,
                           const std::string& path) {
        events.push_back(
            std::string("{\\an7\\pos(0,0)\\q2\\bord0\\shad0\\p1\\1c&H") +
            color + "&\\1a&H" + transparency(visibleTransparency) + "&}" +
            path + "{\\p0}");
    };
    // The overlay remains a bottom-anchored layer; MPV's video rectangle is
    // never resized to make room for it. The stronger lower tint keeps labels
    // legible over both bright and dark footage.
    shape(background, 94, "m 0 474 l 720 474 720 720 0 720 c");
    shape(background, 60, "m 0 568 l 720 568 720 720 0 720 c");
    shape(background, 34, "m 0 628 l 720 628 720 720 0 720 c");
    // A rounded themed backplate also makes missing artwork look intentional.
    shape(panel, 0, videoOverlayRoundedRectPath(34, 510, 132, 132, 14));

    // Battery percentage chip sits immediately to the left of the View chip.
    const bool batteryLow = state.batteryPercent >= 0 && state.batteryPercent <= 15;
    const std::string batteryAccent = batteryLow ? "4D4DFF" : accent;
    shape(panel, 12, videoOverlayRoundedRectPath(456, 486, 108, 36, 11));
    shape(batteryAccent, 0, videoOverlayRoundedRectPath(456, 486, 4, 36, 2));
    // Battery outline, terminal nub, and proportional charge fill bar.
    shape(batteryLow ? "4D4DFF" : secondaryText, 0,
          "m 466 498 l 490 498 490 512 466 512 c");
    shape(panel, 0, "m 468 500 l 488 500 488 510 468 510 c");
    shape(batteryLow ? "4D4DFF" : secondaryText, 0,
          "m 490 502 l 493 502 493 508 490 508 c");
    if (state.batteryPercent > 0) {
        const int batFill = std::max(2, std::min(18, state.batteryPercent * 18 / 100));
        shape(batteryLow ? "4D4DFF" : accent, 0,
              "m 469 501 l " + std::to_string(469 + batFill) + " 501 " +
              std::to_string(469 + batFill) + " 509 469 509 c");
    }

    // Fit mode and the Tabler movement icon sit together in a compact chip.
    shape(panel, 12, videoOverlayRoundedRectPath(574, 486, 112, 36, 11));
    shape(accent, 0, videoOverlayRoundedRectPath(574, 486, 4, 36, 2));

    // Progress uses the same rounded track, accent fill and end marker as the
    // KiddOS music player.
    shape(panel, 0, videoOverlayRoundedRectPath(
        progressX, progressY, progressWidth, progressHeight, 4));
    if (fill > 0) {
        shape(accent, 0, videoOverlayRoundedRectPath(
            progressX, progressY, fill, progressHeight,
            std::min(4, fill / 2)));
        const int markerX = progressX + fill;
        shape(primaryText, 0, "m " + std::to_string(markerX) + " 630 " +
            "b " + std::to_string(markerX + 2) + " 630 " +
            std::to_string(markerX + 6) + " 634 " +
            std::to_string(markerX + 6) + " 638 " +
            "b " + std::to_string(markerX + 6) + " 642 " +
            std::to_string(markerX + 2) + " 646 " +
            std::to_string(markerX) + " 646 " +
            "b " + std::to_string(markerX - 4) + " 646 " +
            std::to_string(markerX - 6) + " 642 " +
            std::to_string(markerX - 6) + " 638 " +
            "b " + std::to_string(markerX - 6) + " 634 " +
            std::to_string(markerX - 4) + " 630 " +
            std::to_string(markerX) + " 630 c");
    }

    const auto text = [&](int x, int y, int alignment, int size,
                          const std::string& color, const std::string& value,
                          const std::string& extra = "\\bord0") {
        std::ostringstream event;
        event << "{\\an" << alignment << "\\pos(" << x << ',' << y
              << ")\\fnCabin\\fs" << size << "\\1c&H" << color
              << "&\\alpha&H" << transparency(0) << "&" << extra << '}'
              << value;
        events.push_back(event.str());
    };
    const auto badge = [&](int x, int width, const std::string& label,
                           int fontSize = 13) {
        shape(accent, 0, videoOverlayRoundedRectPath(x, 669, width, 28, 9));
        text(x + width / 2, 683, 5, fontSize, background,
             escapeAssText(label), "\\b1\\bord0");
    };

    text(184, 495, 7, 15, accent,
         escapeAssText(state.metadata.kind.empty() ? "KIDDOS  /  VIDEO"
                                                   : "KIDDOS  /  " + state.metadata.kind),
         "\\b1\\bord0");
    text(184, 522, 7, 30, primaryText, title,
         "\\b1\\bord1\\3c&H" + background + "&\\shad1");
    if (!subtitle.empty())
        text(184, 559, 7, 18, secondaryText, subtitle);
    if (!state.artworkAvailable)
        text(100, 576, 5, 15, secondaryText, "NO ARTWORK",
             "\\b1\\bord0");

    shape(accent, 0, videoOverlayRoundedRectPath(184, 590, 96, 26, 9));
    text(232, 603, 5, 15, background,
         state.paused ? "PAUSED" : "PLAYING", "\\b1\\bord0");
    const std::string batteryLabel = state.batteryPercent >= 0
        ? std::to_string(state.batteryPercent) + "%" +
          (state.batteryExternalPower ? "+" : "")
        : "--%";
    text(499, 493, 7, 12, secondaryText, "BATTERY", "\\b1\\bord0");
    text(499, 506, 7, 16, batteryLow ? "4D4DFF" : primaryText, batteryLabel, "\\b1\\bord0");
    text(618, 493, 7, 12, secondaryText, "VIEW", "\\b1\\bord0");
    text(618, 506, 7, 16, primaryText, mode, "\\b1\\bord0");
    text(progressX, 648, 7, 16, primaryText, elapsed);
    text(progressX + progressWidth, 648, 9, 16, primaryText, duration);

    if (state.selectHoldActive) {
        constexpr int holdWidth = KiddosUI::kSelectHoldOverlayWidth;
        constexpr int holdHeight = KiddosUI::kSelectHoldOverlayHeight;
        constexpr int holdX = KiddosUI::kSelectHoldOverlayX;
        constexpr int holdY = KiddosUI::kSelectHoldOverlayY;
        const int holdFill = static_cast<int>(
            KiddosUI::selectHoldOverlayFillWidth(state.selectHoldPercent));
        shape(panel, 16,
              videoOverlayRoundedRectPath(holdX, holdY, holdWidth,
                                           holdHeight, 12));
        text(360, 424, 5, 15, primaryText,
             KiddosUI::kSelectHoldOverlayLabel,
             "\\b1\\bord0");
        const auto track = videoOverlayAssColor({
            KiddosUI::systemOverlayTrackChannel(palette.panel.r, palette.text.r),
            KiddosUI::systemOverlayTrackChannel(palette.panel.g, palette.text.g),
            KiddosUI::systemOverlayTrackChannel(palette.panel.b, palette.text.b)});
        shape(track, 0, videoOverlayRoundedRectPath(
            holdX + 28, holdY + 36, 152, 7, 3));
        if (holdFill > 0)
            shape(accent, 0, videoOverlayRoundedRectPath(
                holdX + 28, holdY + 36, holdFill,
                7, std::min(3, holdFill / 2)));
    }

    // Playback controls retain their established KiddOS badge styling. MPV
    // seeks with the D-pad. TV's shoulder buttons change episodes, so that
    // action is shown only for television and never mislabeled as seeking.
    if (state.metadata.kind == "TELEVISION") {
        badge(32, 32, "A");
        text(70, 675, 7, 14, primaryText,
             state.paused ? "PLAY" : "PAUSE");
        badge(164, 46, "D-PAD", 9);
        text(218, 675, 7, 12, primaryText, "SEEK");
        badge(300, 32, "Y");
        text(338, 675, 7, 12, primaryText, "VIEW");
        badge(430, 42, "SEL", 10);
        text(480, 675, 7, 12, primaryText, "HOLD TO EXIT");
        badge(570, 40, "L/R", 10);
        text(618, 675, 7, 10, primaryText, "EPISODE");
    } else {
        badge(32, 32, "A");
        text(70, 675, 7, 14, primaryText,
             state.paused ? "PLAY" : "PAUSE");
        badge(164, 46, "D-PAD", 9);
        text(218, 675, 7, 12, primaryText, "SEEK");
        badge(300, 32, "Y");
        text(338, 675, 7, 12, primaryText, "VIEW");
        badge(430, 42, "SEL", 10);
        text(480, 675, 7, 12, primaryText, "HOLD TO EXIT");
    }
    return events;
}

class MpvVideoOverlay {
public:
    using Clock = std::chrono::steady_clock;

    explicit MpvVideoOverlay(
        VideoOverlayMetadata metadata = {},
        VideoPresentation initial = VideoPresentation::Fit);
    MpvVideoOverlay(const MpvVideoOverlay&) = delete;
    MpvVideoOverlay& operator=(const MpvVideoOverlay&) = delete;
    ~MpvVideoOverlay();

    void setMetadata(VideoOverlayMetadata metadata);
    void setPlaylistIndex(int index);
    void activity(Clock::time_point now, bool seeking = false);
    void seekReleased(Clock::time_point now);
    void cyclePresentation(Clock::time_point now);
    void setSelectHoldProgress(bool active, unsigned percent,
                               Clock::time_point now);
    void showSystemControl(const KiddosControl::Event& event, Clock::time_point now);
    bool sendCommand(const std::string& command);
    bool poll(const std::string& socketPath, Clock::time_point now);
    void clear();

    VideoPresentation presentation() const;
    const VideoOverlayState& state() const;

private:
    struct Impl;
    Impl* impl_;
};

} // namespace KiddosServices
