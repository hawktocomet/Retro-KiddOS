// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "../input/Input.hpp"
#include "../navigation/LibraryGrid.hpp"
#include "../navigation/LibraryNavigator.hpp"
#include "../navigation/Navigation.hpp"
#include "../screens/ScreenState.hpp"
#include <memory>

namespace KiddosPin { class PinWorkflow; }
namespace KiddosServices {
class MusicWorkflow;
class MediaPlaybackWorkflow;
class MultiplayerWorkflow;
}

class Application {
public:
    Application();
    ~Application();
    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;

    int run();

private:
    KiddosUI::LibraryNavigator library_{4};
    KiddosUI::LibraryGrid homeGrid_{4};
    int action_ = 0;
    int menuSelected_ = 0;
    KiddosNavigation::Navigation navigation_;
    std::unique_ptr<KiddosPin::PinWorkflow> pinWorkflow_;
    std::unique_ptr<KiddosServices::MusicWorkflow> musicWorkflow_;
    std::unique_ptr<KiddosServices::MediaPlaybackWorkflow> mediaPlaybackWorkflow_;
    std::unique_ptr<KiddosServices::MultiplayerWorkflow> multiplayerWorkflow_;
    KiddosScreens::MediaBrowserState mediaBrowser_;
    bool running_ = true;
};
