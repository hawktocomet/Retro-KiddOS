// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <SDL.h>

namespace KiddosServices {

enum class JoystickHotplugResult {
    Ignored,
    Connected,
    Disconnected,
};

// SDL video startup can overlap udev coldplug. Keep the first usable
// controller attached when the joystick device appears after SDL_Init.
inline JoystickHotplugResult handleJoystickHotplug(
    const SDL_Event& event, SDL_Joystick*& joystick) {
    if (event.type == SDL_JOYDEVICEADDED) {
        if (joystick) return JoystickHotplugResult::Ignored;
        joystick = SDL_JoystickOpen(event.jdevice.which);
        return joystick ? JoystickHotplugResult::Connected
                        : JoystickHotplugResult::Ignored;
    }

    if (event.type != SDL_JOYDEVICEREMOVED || !joystick ||
        SDL_JoystickInstanceID(joystick) != event.jdevice.which) {
        return JoystickHotplugResult::Ignored;
    }

    SDL_JoystickClose(joystick);
    joystick = nullptr;
    for (int index = 0; index < SDL_NumJoysticks(); ++index) {
        if (SDL_JoystickGetDeviceInstanceID(index) == event.jdevice.which)
            continue;
        joystick = SDL_JoystickOpen(index);
        if (joystick) break;
    }
    return JoystickHotplugResult::Disconnected;
}

} // namespace KiddosServices
