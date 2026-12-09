// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <linux/input.h>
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

enum class VideoPresentation { Fit, Stretch, Crop };

struct VideoPresentationProperties {
    double aspectOverride;
    double panscan;
};

struct VideoOverlayMetadata {
    std::string title;
    std::string subtitle;
    std::string artworkPath;
    std::string kind;
};

struct VideoOverlayState {
    VideoOverlayMetadata metadata;
    double positionSeconds = 0.0;
    double durationSeconds = 0.0;
    bool hasPosition = false;
    bool hasDuration = false;
    bool paused = false;
    bool seeking = false;
    int playlistPosition = -1;
    VideoPresentation presentation = VideoPresentation::Fit;
    std::string transientNotice;
};

inline constexpr auto kVideoOverlayIdleTimeout = std::chrono::seconds(3);
inline constexpr auto kVideoOverlayFadeDuration = std::chrono::milliseconds(250);
inline constexpr int kVideoOverlayArtworkWidth = 124;
inline constexpr int kVideoOverlayArtworkHeight = 124;
inline constexpr int kVideoOverlayArtworkX = 38;
inline constexpr int kVideoOverlayArtworkY = 514;

inline const char* videoPresentationLabel(VideoPresentation presentation) {
    switch (presentation) {
    case VideoPresentation::Fit: return "FIT";
    case VideoPresentation::Stretch: return "STRETCH";
    case VideoPresentation::Crop: return "CROP";
    }
    return "FIT";
}

inline VideoPresentation nextVideoPresentation(VideoPresentation mode) {
    switch (mode) {
    case VideoPresentation::Fit: return VideoPresentation::Stretch;
    case VideoPresentation::Stretch: return VideoPresentation::Crop;
    case VideoPresentation::Crop: return VideoPresentation::Fit;
    }
    return VideoPresentation::Fit;
}

inline constexpr VideoPresentationProperties videoPresentationProperties(
    VideoPresentation presentation) {
    switch (presentation) {
    case VideoPresentation::Fit: return {-1.0, 0.0};
    case VideoPresentation::Stretch: return {1.0, 0.0};
    case VideoPresentation::Crop: return {-1.0, 1.0};
    }
    return {-1.0, 0.0};
}

class VideoPresentationButton {
public:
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
    constexpr int panelAlpha = 80; // Translucent blue-black surface.
    constexpr int progressWidth = 476;
    const int fill = static_cast<int>(std::lround(progressWidth * ratio));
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
    events.reserve(26);
    const auto shape = [&](const char* color, int visibleTransparency,
                           const std::string& path) {
        events.push_back(
            std::string("{\\an7\\pos(0,0)\\q2\\bord0\\shad0\\p1\\1c&H") +
            color + "&\\1a&H" + transparency(visibleTransparency) + "&}" +
            path + "{\\p0}");
    };
    // Separate vector events keep every graphic independently positioned by MPV.
    shape("0C1224", panelAlpha + 34, "m 0 474 l 720 474 720 528 0 528 c");
    shape("0C1224", panelAlpha + 20, "m 0 528 l 720 528 720 578 0 578 c");
    shape("0C1224", panelAlpha + 10, "m 0 578 l 720 578 720 632 0 632 c");
    shape("0C1224", panelAlpha, "m 0 632 l 720 632 720 720 0 720 c");
    // Artwork frame and accent bar follow the blue KiddOS music theme.
    shape("50BEFF", 0, "m 34 510 l 166 510 166 642 34 642 c");
    shape("1C3044", 0, "m 184 634 l 660 634 660 642 184 642 c");
    shape("50BEFF", 0, "m 184 634 l " + std::to_string(184 + fill) +
          " 634 " + std::to_string(184 + fill) + " 642 184 642 c");
    // Controller glyph pills echo the music player's warm button styling.
    shape("50BEFF", 0, "m 36 669 l 64 669 64 697 36 697 c");
    shape("50BEFF", 0, "m 164 669 l 210 669 210 697 164 697 c");
    shape("50BEFF", 0, "m 310 669 l 338 669 338 697 310 697 c");
    shape("50BEFF", 0, "m 500 669 l 556 669 556 697 500 697 c");
    const auto text = [&](int x, int y, int alignment, int size,
                          const char* color, const std::string& value,
                          const char* extra = "\\bord0") {
        std::ostringstream event;
        event << "{\\an" << alignment << "\\pos(" << x << ',' << y
              << ")\\fnCabin\\fs" << size << "\\1c&H" << color
              << "&\\alpha&H" << transparency(0) << "&" << extra << '}'
              << value;
        events.push_back(event.str());
    };
    text(184, 500, 7, 17, "50BEFF",
         escapeAssText(state.metadata.kind.empty() ? "KIDDOS  /  VIDEO"
                                                   : "KIDDOS  /  " + state.metadata.kind));
    text(184, 526, 7, 32, "F5F8FF", title,
         "\\bord1\\3c&H0C121C&\\shad1");
    text(184, 570, 7, 19, "9BB1D7", subtitle);
    text(184, 597, 7, 17, "F5F8FF", state.paused ? "PAUSED" : "PLAYING");
    text(686, 500, 9, 16, "50BEFF", std::string("VIEW  /  ") + mode);
    text(184, 648, 7, 17, "F5F8FF", elapsed);
    text(660, 648, 9, 17, "F5F8FF", duration);
    text(43, 673, 7, 16, "0C1224", "B");
    text(72, 674, 7, 16, "F5F8FF", state.paused ? "PLAY" : "PAUSE");
    text(170, 673, 7, 16, "0C1224", "L / R");
    text(218, 674, 7, 16, "F5F8FF", "SEEK");
    text(319, 673, 7, 16, "0C1224", "Y");
    text(346, 674, 7, 16, "F5F8FF", "CHANGE VIEW");
    text(503, 673, 7, 13, "0C1224", "START+SEL");
    text(564, 674, 7, 16, "F5F8FF", "x2 EXIT");
    return events;
}

class MpvVideoOverlay {
public:
    using Clock = std::chrono::steady_clock;

    explicit MpvVideoOverlay(VideoOverlayMetadata metadata = {});
    MpvVideoOverlay(const MpvVideoOverlay&) = delete;
    MpvVideoOverlay& operator=(const MpvVideoOverlay&) = delete;
    ~MpvVideoOverlay();

    void setMetadata(VideoOverlayMetadata metadata);
    void setPlaylistIndex(int index);
    void activity(Clock::time_point now, bool seeking = false);
    void seekReleased(Clock::time_point now);
    void cyclePresentation(Clock::time_point now);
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
