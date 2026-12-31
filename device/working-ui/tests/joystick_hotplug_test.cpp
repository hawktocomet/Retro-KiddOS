// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../services/JoystickHotplug.hpp"

#include <cassert>
#include <cstdio>

int main() {
    assert(SDL_Init(SDL_INIT_JOYSTICK) == 0);
    SDL_JoystickEventState(SDL_ENABLE);
    SDL_Event event{};
    while (SDL_PollEvent(&event)) {}

    SDL_Joystick* joystick = nullptr;
    const int deviceIndex = SDL_JoystickAttachVirtual(
        SDL_JOYSTICK_TYPE_GAMECONTROLLER, 0, 4, 1);
    assert(deviceIndex >= 0);
    SDL_PumpEvents();

    bool connected = false;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_JOYDEVICEADDED &&
            KiddosServices::handleJoystickHotplug(event, joystick) ==
                KiddosServices::JoystickHotplugResult::Connected) {
            connected = true;
        }
    }
    assert(connected && joystick);
    assert(SDL_JoystickGetAttached(joystick) == SDL_TRUE);

    assert(SDL_JoystickDetachVirtual(deviceIndex) == 0);
    SDL_PumpEvents();
    bool disconnected = false;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_JOYDEVICEREMOVED &&
            KiddosServices::handleJoystickHotplug(event, joystick) ==
                KiddosServices::JoystickHotplugResult::Disconnected) {
            disconnected = true;
        }
    }
    assert(disconnected && joystick == nullptr);

    SDL_QuitSubSystem(SDL_INIT_JOYSTICK);
    SDL_Quit();
    std::puts("PASS: late joystick arrival and removal preserve SDL input ownership");
}
