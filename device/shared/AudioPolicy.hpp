// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <algorithm>

namespace KiddosAudio {

constexpr int kLogicalVolumeStep = 5;
constexpr int kLogicalVolumeMax = 100;
constexpr int kMixerVolumeMin = 119;
constexpr int kMixerVolumeMax = 237;
constexpr int kDefaultMaximumVolume = 40;
constexpr int kDefaultVolume = 25;

struct Settings {
    int volume = kDefaultVolume;       // Last audible level, for unmute.
    int maximum = kDefaultMaximumVolume;
    bool muted = false;
};

inline int mixerValue(int logicalVolume) noexcept {
    const int volume = std::clamp(logicalVolume, 0, kLogicalVolumeMax);
    return kMixerVolumeMin + ((kMixerVolumeMax - kMixerVolumeMin) * volume) / 100;
}

inline int logicalValue(int mixerVolume) noexcept {
    const int mixer = std::clamp(mixerVolume, kMixerVolumeMin,
                                 kMixerVolumeMax);
    return ((mixer - kMixerVolumeMin) * 100 + 59) /
           (kMixerVolumeMax - kMixerVolumeMin);
}

inline void normalize(Settings& settings) noexcept {
    settings.maximum = std::clamp(settings.maximum, 0, kLogicalVolumeMax);
    settings.volume = std::clamp(settings.volume, 0, settings.maximum);
    if (settings.maximum == 0 || settings.volume == 0)
        settings.muted = true;
}

inline bool adjust(Settings& settings, int direction) noexcept {
    normalize(settings);
    const Settings before = settings;

    if (direction > 0) {
        if (settings.maximum == 0)
            return false;
        settings.volume = std::min(settings.maximum,
                                   settings.volume + kLogicalVolumeStep);
        if (settings.volume == 0)
            settings.volume = std::min(settings.maximum,
                                       kLogicalVolumeStep);
        settings.muted = false;
    } else if (direction < 0 && !settings.muted) {
        if (settings.volume <= kLogicalVolumeStep) {
            settings.muted = true;
        } else {
            settings.volume -= kLogicalVolumeStep;
        }
    }

    return settings.volume != before.volume ||
           settings.maximum != before.maximum ||
           settings.muted != before.muted;
}

inline bool toggleMute(Settings& settings) noexcept {
    normalize(settings);
    if (settings.maximum == 0)
        return false;
    settings.muted = !settings.muted;
    if (!settings.muted && settings.volume == 0)
        settings.volume = std::min(kDefaultVolume, settings.maximum);
    return true;
}

inline bool setMaximum(Settings& settings, int maximum) noexcept {
    const Settings before = settings;
    settings.maximum = std::clamp(maximum, 0, kLogicalVolumeMax);
    settings.volume = std::min(settings.volume, settings.maximum);
    if (settings.maximum == 0 || settings.volume == 0)
        settings.muted = true;
    return settings.volume != before.volume ||
           settings.maximum != before.maximum ||
           settings.muted != before.muted;
}

inline int effectiveVolume(const Settings& settings) noexcept {
    return settings.muted ? 0 : std::clamp(settings.volume, 0,
                                            settings.maximum);
}

}  // namespace KiddosAudio
