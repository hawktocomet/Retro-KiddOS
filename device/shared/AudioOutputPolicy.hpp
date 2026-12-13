// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "AudioPolicy.hpp"

#include <vector>

namespace KiddosAudio {

enum class OutputOperation {
    MuteGuard,
    SetMixer,
    EnablePath,
    DisablePath,
    VerifyMixer,
    UnmuteGuard,
};

struct OutputStep {
    OutputOperation operation;
    int value = 0;
};

inline std::vector<OutputStep> outputPlan(Settings settings,
                                          bool pathKnownEnabled) {
    normalize(settings);
    const int logical = effectiveVolume(settings);
    if (logical == 0) {
        std::vector<OutputStep> steps{{OutputOperation::MuteGuard, 1}};
        steps.push_back({OutputOperation::DisablePath, 0});
        steps.push_back({OutputOperation::SetMixer, kMixerVolumeMin});
        steps.push_back({OutputOperation::VerifyMixer, kMixerVolumeMin});
        return steps;
    }

    const int mixer = mixerValue(logical);
    if (pathKnownEnabled) {
        // The active route is already safe and capped. Changing only its
        // mixer gain must not gate the shared PCM stream during playback.
        return {{OutputOperation::SetMixer, mixer},
                {OutputOperation::VerifyMixer, mixer}};
    }

    std::vector<OutputStep> steps{{OutputOperation::MuteGuard, 1}};
    steps.push_back({OutputOperation::SetMixer, mixer});
    steps.push_back({OutputOperation::EnablePath, 1});
    // Enabling the hardware route can reset its gain to 245. Reapply the
    // capped target while the software guard is still muted.
    steps.push_back({OutputOperation::SetMixer, mixer});
    steps.push_back({OutputOperation::VerifyMixer, mixer});
    steps.push_back({OutputOperation::UnmuteGuard, 0});
    return steps;
}

template <typename Execute, typename FailSafe>
bool applyOutputPlan(Settings settings, bool pathKnownEnabled,
                     Execute&& execute, FailSafe&& failSafe) {
    for (const OutputStep& step : outputPlan(settings, pathKnownEnabled)) {
        if (!execute(step)) {
            failSafe();
            return false;
        }
    }
    return true;
}

}  // namespace KiddosAudio
