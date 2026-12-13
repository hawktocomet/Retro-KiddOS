// SPDX-License-Identifier: GPL-3.0-or-later

#include "../AudioOutputPolicy.hpp"

#include <cstdio>
#include <vector>

namespace {
int failures = 0;

void check(const char* name, bool condition) {
    std::printf("%s: %s\n", condition ? "PASS" : "FAIL", name);
    if (!condition) ++failures;
}

struct Recorder {
    std::vector<KiddosAudio::OutputStep> steps;
    int failAt = -1;
    int failSafeCalls = 0;

    bool execute(const KiddosAudio::OutputStep& step) {
        const int index = static_cast<int>(steps.size());
        steps.push_back(step);
        return index != failAt;
    }

    void failSafe() { ++failSafeCalls; }
};

using KiddosAudio::OutputOperation;

bool isOperation(const KiddosAudio::OutputStep& step,
                 OutputOperation operation, int value) {
    return step.operation == operation && step.value == value;
}
}

int main() {
    using namespace KiddosAudio;

    Recorder unmute;
    const bool applied = applyOutputPlan(Settings{25, 40, false}, false,
        [&](const OutputStep& step) { return unmute.execute(step); },
        [&] { unmute.failSafe(); });
    check("startup/unmute route plan succeeds", applied &&
          unmute.failSafeCalls == 0);
    check("route is muted before any hardware change",
          !unmute.steps.empty() &&
          isOperation(unmute.steps.front(), OutputOperation::MuteGuard, 1));
    check("unmute restores exact logical gain under the 40 cap",
          unmute.steps.size() == 6 &&
          isOperation(unmute.steps[1], OutputOperation::SetMixer, 148) &&
          isOperation(unmute.steps[2], OutputOperation::EnablePath, 1) &&
          isOperation(unmute.steps[3], OutputOperation::SetMixer, 148) &&
          isOperation(unmute.steps[4], OutputOperation::VerifyMixer, 148));
    check("audio gate opens only after the capped mixer is verified",
          isOperation(unmute.steps.back(), OutputOperation::UnmuteGuard, 0));

    Recorder capped;
    (void)applyOutputPlan(Settings{40, 15, false}, false,
        [&](const OutputStep& step) { return capped.execute(step); },
        [&] { capped.failSafe(); });
    check("parent cap clamps restored output before the gate opens",
          capped.steps.size() == 6 &&
          isOperation(capped.steps[1], OutputOperation::SetMixer, 136) &&
          isOperation(capped.steps[3], OutputOperation::SetMixer, 136) &&
          isOperation(capped.steps[4], OutputOperation::VerifyMixer, 136));

    Recorder cappedLive;
    (void)applyOutputPlan(Settings{40, 15, false}, true,
        [&](const OutputStep& step) { return cappedLive.execute(step); },
        [&] { cappedLive.failSafe(); });
    check("live mixer gain remains under the parent maximum without gating",
          cappedLive.steps.size() == 2 &&
          isOperation(cappedLive.steps[0], OutputOperation::SetMixer, 136) &&
          isOperation(cappedLive.steps[1], OutputOperation::VerifyMixer, 136));

    Recorder muted;
    (void)applyOutputPlan(Settings{25, 40, true}, true,
        [&](const OutputStep& step) { return muted.execute(step); },
        [&] { muted.failSafe(); });
    check("mute keeps guard closed and turns playback path off",
          muted.steps.size() == 4 &&
          isOperation(muted.steps[0], OutputOperation::MuteGuard, 1) &&
          isOperation(muted.steps[1], OutputOperation::DisablePath, 0) &&
          isOperation(muted.steps[2], OutputOperation::SetMixer, 119) &&
          isOperation(muted.steps[3], OutputOperation::VerifyMixer, 119));

    Recorder alreadyEnabled;
    (void)applyOutputPlan(Settings{30, 40, false}, true,
        [&](const OutputStep& step) { return alreadyEnabled.execute(step); },
        [&] { alreadyEnabled.failSafe(); });
    bool pathEnableAppeared = false;
    for (const auto& step : alreadyEnabled.steps)
        pathEnableAppeared |= step.operation == OutputOperation::EnablePath;
    check("volume adjustment does not reopen an already active route",
          !pathEnableAppeared);
    check("live gain change leaves the shared audio guard open",
          alreadyEnabled.steps.size() == 2 &&
          isOperation(alreadyEnabled.steps[0], OutputOperation::SetMixer, 154) &&
          isOperation(alreadyEnabled.steps[1], OutputOperation::VerifyMixer, 154));

    Recorder failure;
    failure.failAt = 2;  // The hardware route write fails after the guard is closed.
    const bool failed = applyOutputPlan(Settings{25, 40, false}, false,
        [&](const OutputStep& step) { return failure.execute(step); },
        [&] { failure.failSafe(); });
    check("route failure keeps output fail-closed", !failed &&
          failure.failSafeCalls == 1 && failure.steps.size() == 3);

    Recorder zero;
    (void)applyOutputPlan(Settings{0, 40, false}, true,
        [&](const OutputStep& step) { return zero.execute(step); },
        [&] { zero.failSafe(); });
    check("logical zero never releases the output guard",
          zero.steps.size() == 4 &&
          isOperation(zero.steps[0], OutputOperation::MuteGuard, 1) &&
          isOperation(zero.steps[1], OutputOperation::DisablePath, 0) &&
          zero.steps.back().operation == OutputOperation::VerifyMixer);

    return failures == 0 ? 0 : 1;
}
