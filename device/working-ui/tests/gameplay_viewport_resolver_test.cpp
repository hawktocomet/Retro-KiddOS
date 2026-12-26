// SPDX-License-Identifier: GPL-3.0-or-later

#include "../services/GameplayViewportResolver.hpp"

#include <cassert>

int main() {
    KiddosGames::GameplayViewportResolution resolved;
    auto profile = KiddosGames::GameDisplayProfile{};

    profile.screenScaling = KiddosDisplay::Scaling::Fit;
    assert(KiddosGames::resolveGameplayViewport("gb", profile, resolved));
    assert(resolved.viewport.x == 0 && resolved.viewport.y == 36 &&
           resolved.viewport.width == 720 && resolved.viewport.height == 648);
    assert(resolved.preserveAspectRatio);

    assert(KiddosGames::resolveGameplayViewport("gba", profile, resolved));
    assert(resolved.viewport.x == 0 && resolved.viewport.y == 120 &&
           resolved.viewport.width == 720 && resolved.viewport.height == 480);
    assert(KiddosGames::resolveGameplayViewport("nes", profile, resolved));
    assert(resolved.viewport.x == 0 && resolved.viewport.y == 90 &&
           resolved.viewport.width == 720 && resolved.viewport.height == 540);
    assert(KiddosGames::resolveGameplayViewport("ngp", profile, resolved));
    assert(resolved.viewport.x == 0 && resolved.viewport.y == 18 &&
           resolved.viewport.width == 720 && resolved.viewport.height == 684);

    assert(KiddosGames::resolveGameplayViewport("arcade", profile, resolved));
    assert(resolved.viewport.x == 0 && resolved.viewport.y == 0 &&
           resolved.viewport.width == 720 && resolved.viewport.height == 720);
    assert(resolved.preserveAspectRatio && resolved.coreProvidedAspectRatio);

    assert(KiddosGames::resolveGameplayViewport(
        "gb", profile, resolved, 268, 268));
    assert(resolved.viewport.x == 0 && resolved.viewport.y == 13 &&
           resolved.viewport.width == 268 && resolved.viewport.height == 241);

    profile.screenScaling = KiddosDisplay::Scaling::Stretch;
    assert(KiddosGames::resolveGameplayViewport("gb", profile, resolved));
    assert(resolved.viewport.x == 0 && resolved.viewport.y == 0 &&
           resolved.viewport.width == 720 && resolved.viewport.height == 720);
    assert(!resolved.preserveAspectRatio);
    assert(!KiddosGames::resolveGameplayViewport("unknown", profile, resolved,
                                                 0, 720));

    profile.screenScaling = KiddosDisplay::Scaling::Fit;
    assert(!KiddosGames::resolveGameplayViewport("unknown", profile, resolved));
    return 0;
}
