// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "../shared/AudioPolicy.hpp"

namespace kiddos {

class VolumeController {
public:
    VolumeController() = default;
    ~VolumeController();

    VolumeController(const VolumeController&) = delete;
    VolumeController& operator=(const VolumeController&) = delete;

    bool initialize(bool apply);
    bool poll();
    bool reloadSettings();
    // Re-read the authoritative parent setting and establish the guarded
    // output gain before a newly launched media process can emit audio.
    bool prepareForPlayback();
    bool toggleMute();
    const KiddosAudio::Settings& settings() const noexcept { return settings_; }

private:
    int up_fd_ = -1;
    int down_fd_ = -1;
    int last_up_ = 1;
    int last_down_ = 1;
    int candidate_up_ = 1;
    int candidate_down_ = 1;
    int up_samples_ = 0;
    int down_samples_ = 0;
    bool apply_ = false;
    bool guard_ready_ = false;
    bool path_enabled_ = false;
    KiddosAudio::Settings settings_{};

    bool openGpio(int number, int& fd);
    bool readGpio(int fd, int& value);
    bool readMixer(int& left, int& right);
    bool readMixerControl(const char* control, int& value);
    bool readGuardMuted(bool& muted);
    bool writeMixer(int value);
    bool writePlaybackPath(bool enabled);
    bool writeGuardMuted(bool muted);
    bool openGuardPcm();
    bool applyPolicy(bool forceGuardedTransition = false);
    bool persist();
    bool adjust(int direction);
};

}  // namespace kiddos
