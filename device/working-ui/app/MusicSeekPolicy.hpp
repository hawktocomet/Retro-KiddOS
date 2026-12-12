// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet
#pragma once

#include "../input/Input.hpp"
#include "../navigation/Navigation.hpp"

namespace KiddosApp {

constexpr double storySeekSeconds(KiddosNavigation::Screen screen,
                                  KiddosInput::Action action,
                                  bool storyMode) {
    if (!storyMode || screen != KiddosNavigation::Screen::NowPlaying)
        return 0.0;
    if (action == KiddosInput::Action::Left) return -15.0;
    if (action == KiddosInput::Action::Right) return 15.0;
    return 0.0;
}

} // namespace KiddosApp
