// SPDX-License-Identifier: GPL-3.0-or-later

#include "../AudioPolicy.hpp"

#include <cstdio>

namespace {
int failures = 0;
void check(const char* name, bool condition) {
    std::printf("%s: %s\n", condition ? "PASS" : "FAIL", name);
    if (!condition) ++failures;
}
}

int main() {
    using namespace KiddosAudio;
    check("logical mute maps to the hardware floor", mixerValue(0) == 119);
    check("full scale maps to ALSA maximum", mixerValue(100) == 237);
    check("default cap maps to a reduced hardware setting", mixerValue(40) == 166);

    Settings state{25, 40, false};
    check("mute toggle remembers the prior level", toggleMute(state) &&
          state.muted && state.volume == 25 && effectiveVolume(state) == 0);
    check("unmute toggle restores the exact previous logical level",
          toggleMute(state) && !state.muted && state.volume == 25 &&
          effectiveVolume(state) == 25);
    check("second mute also leaves the restore level unchanged",
          toggleMute(state) && state.muted && state.volume == 25);
    check("volume up unmutes and raises level", adjust(state, 1) &&
          !state.muted && state.volume == 30);
    check("down reduces one logical step", adjust(state, -1) &&
          state.volume == 25 && !state.muted);
    state = {5, 40, false};
    check("down from one step enters mute without losing restore level",
          adjust(state, -1) && state.muted && state.volume == 5);
    check("up while muted restores at the next step", adjust(state, 1) &&
          !state.muted && state.volume == 10);
    state = {80, 100, false};
    check("lowered maximum clamps saved volume", setMaximum(state, 35) &&
          state.maximum == 35 && state.volume == 35);
    check("unmute remains capped after the parent lowers the maximum",
          toggleMute(state) && state.volume == 35 && state.maximum == 35 &&
          toggleMute(state) && state.volume == 35 &&
          effectiveVolume(state) == 35);
    check("logical zero remains muted and has zero effective output",
          setMaximum(state, 0) && state.volume == 0 && state.muted &&
          effectiveVolume(state) == 0);

    return failures == 0 ? 0 : 1;
}
