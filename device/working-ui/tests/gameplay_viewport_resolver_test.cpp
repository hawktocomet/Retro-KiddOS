// SPDX-License-Identifier: GPL-3.0-or-later

#include "../services/GameplayViewportResolver.hpp"

#include <cassert>
#include <string>

int main() {
    KiddosGames::GameplayViewportResolution resolved;
    auto profile = KiddosGames::GameDisplayProfile{};

    profile.bezelEnabled = false;
    profile.screenScaling = KiddosDisplay::Scaling::Fit;
    assert(KiddosGames::resolveGameplayViewport("gb", profile, resolved));
    assert(resolved.viewport.x == 0 && resolved.viewport.y == 36 &&
           resolved.viewport.width == 720 && resolved.viewport.height == 648);
    assert(resolved.preserveAspectRatio && !resolved.bezelApplied);

    assert(KiddosGames::resolveGameplayViewport("gba", profile, resolved));
    assert(resolved.viewport.x == 0 && resolved.viewport.y == 120 &&
           resolved.viewport.width == 720 && resolved.viewport.height == 480);
    assert(KiddosGames::resolveGameplayViewport("nes", profile, resolved));
    assert(resolved.viewport.x == 0 && resolved.viewport.y == 90 &&
           resolved.viewport.width == 720 && resolved.viewport.height == 540);
    assert(KiddosGames::resolveGameplayViewport("ngp", profile, resolved));
    assert(resolved.viewport.x == 0 && resolved.viewport.y == 18 &&
           resolved.viewport.width == 720 && resolved.viewport.height == 684);

    profile.bezelEnabled = true;
    profile.screenScaling = KiddosDisplay::Scaling::Stretch;
    assert(KiddosGames::resolveGameplayViewport("gb", profile, resolved));
    assert(resolved.viewport.x == 0 && resolved.viewport.y == 36 &&
           resolved.viewport.width == 720 && resolved.viewport.height == 648);
    assert(resolved.bezelApplied &&
           resolved.bezelAssetName == "kiddos-bezel-gb-blue.png" &&
           resolved.bezelSourceAssetName == "themes/Blue/gb.png" &&
           resolved.preserveAspectRatio);
    assert(KiddosGames::resolveGameplayViewport(
        "gb", profile, resolved, 720, 720, "Pink"));
    assert(resolved.bezelAssetName == "kiddos-bezel-gb-pink.png" &&
           resolved.bezelSourceAssetName == "themes/Pink/gb.png");
    assert(KiddosGames::resolveGameplayViewport(
        "mastersystem", profile, resolved, 720, 720, "Pink"));
    assert(resolved.bezelAssetName == "kiddos-bezel-mastersystem.png");

    profile.bezelEnabled = false;
    profile.screenScaling = KiddosDisplay::Scaling::Fit;
    assert(KiddosGames::resolveGameplayViewport("arcade", profile, resolved));
    assert(resolved.viewport.x == 0 && resolved.viewport.y == 0 &&
           resolved.viewport.width == 720 && resolved.viewport.height == 720);
    assert(resolved.preserveAspectRatio &&
           resolved.coreProvidedAspectRatio && !resolved.bezelApplied);

    // No global orientation is applied to Arcade Fit. RetroArch uses each
    // loaded game's core-provided geometry, including portrait ratios.
    profile.bezelEnabled = true;
    assert(KiddosGames::resolveGameplayViewport("arcade", profile, resolved));
    assert(resolved.viewport.x == 0 && resolved.viewport.y == 90 &&
           resolved.viewport.width == 720 && resolved.viewport.height == 540);
    assert(resolved.bezelApplied && resolved.preserveAspectRatio &&
           !resolved.coreProvidedAspectRatio && resolved.aspectFitShader);
    assert(resolved.bezelAssetName ==
           "kiddos-bezel-arcade-horizontal-blue.png");
    assert(resolved.bezelSourceAssetName ==
           "themes/Blue/arcade-horizontal.png");

    profile.screenScaling = KiddosDisplay::Scaling::Fit;
    assert(KiddosGames::resolveGameplayViewport("arcade", profile, resolved));
    assert(resolved.bezelApplied && resolved.preserveAspectRatio &&
           resolved.aspectFitShader &&
           resolved.viewport.x == 0 && resolved.viewport.y == 90 &&
           resolved.viewport.width == 720 && resolved.viewport.height == 540);
    profile.screenScaling = KiddosDisplay::Scaling::Stretch;
    assert(KiddosGames::resolveGameplayViewport("arcade", profile, resolved));
    assert(resolved.bezelApplied && !resolved.preserveAspectRatio &&
           !resolved.aspectFitShader &&
           resolved.viewport.x == 0 && resolved.viewport.y == 90 &&
           resolved.viewport.width == 720 && resolved.viewport.height == 540);

    assert(KiddosGames::resolveGameplayViewport(
        "gb", profile, resolved, 268, 268));
    assert(resolved.viewport.x == 0 && resolved.viewport.y == 13 &&
           resolved.viewport.width == 268 && resolved.viewport.height == 241);

    profile.bezelEnabled = false;
    profile.screenScaling = KiddosDisplay::Scaling::Stretch;
    assert(KiddosGames::resolveGameplayViewport("gb", profile, resolved));
    assert(resolved.viewport.x == 0 && resolved.viewport.y == 0 &&
           resolved.viewport.width == 720 && resolved.viewport.height == 720);
    assert(!resolved.preserveAspectRatio && !resolved.bezelApplied);
    assert(!KiddosGames::resolveGameplayViewport("unknown", profile, resolved,
                                                 0, 720));

    profile.screenScaling = KiddosDisplay::Scaling::Fit;
    assert(!KiddosGames::resolveGameplayViewport("unknown", profile, resolved));
    return 0;
}
