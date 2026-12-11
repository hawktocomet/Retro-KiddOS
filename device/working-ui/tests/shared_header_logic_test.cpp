// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../input/Input.hpp"
#include "../ui/SharedHeader.hpp"
#include "../../shared/HardwareControlProtocol.hpp"

#include <array>
#include <cassert>
#include <cstring>

using KiddosUI::HeaderContext;
using KiddosUI::HeaderHintIcon;

int main() {
    const auto home = KiddosUI::headerHints(HeaderContext::Home);
    assert(home.first.icon == HeaderHintIcon::Move);
    assert(std::strcmp(home.first.label, "MOVE") == 0);
    assert(home.second.icon == HeaderHintIcon::A);
    assert(std::strcmp(home.second.label, "SELECT") == 0);

    const auto movies = KiddosUI::headerHints(HeaderContext::Movies);
    assert(movies.first.icon == HeaderHintIcon::Move);
    assert(movies.second.icon == HeaderHintIcon::A);
    const auto television = KiddosUI::headerHints(HeaderContext::TVShows);
    assert(television.first.icon == HeaderHintIcon::Move);
    const auto music = KiddosUI::headerHints(HeaderContext::Music);
    assert(music.first.icon == HeaderHintIcon::Move);
    const auto nowPlaying = KiddosUI::headerHints(HeaderContext::NowPlaying);
    assert(nowPlaying.first.icon == HeaderHintIcon::SelectHold);
    assert(std::strcmp(nowPlaying.first.label, "HOLD TO EXIT") == 0);
    assert(nowPlaying.second.icon == HeaderHintIcon::Pocket);
    assert(std::strcmp(nowPlaying.second.label, "Pocket Mode") == 0);
    assert(nowPlaying.second.icon != HeaderHintIcon::X);

    const auto pocketedNowPlaying =
        KiddosUI::headerHints(HeaderContext::NowPlaying, true);
    assert(pocketedNowPlaying.first.icon == HeaderHintIcon::LR);
    assert(std::strcmp(pocketedNowPlaying.first.label, "TRACKS") == 0);
    assert(pocketedNowPlaying.second.icon == HeaderHintIcon::Pocket);
    assert(std::strcmp(pocketedNowPlaying.second.label,
                       "WAKE SCREEN") == 0);
    const auto pocketedPlaylist =
        KiddosUI::headerHints(HeaderContext::MusicPlaylist, true);
    assert(pocketedPlaylist.first.icon == HeaderHintIcon::LR);
    assert(pocketedPlaylist.second.icon == HeaderHintIcon::Pocket);
    const auto pocketedHome = KiddosUI::headerHints(HeaderContext::Home, true);
    assert(pocketedHome.first.icon == HeaderHintIcon::None);
    assert(pocketedHome.second.icon == HeaderHintIcon::Pocket);
    assert(std::strcmp(pocketedHome.second.label, "WAKE SCREEN") == 0);

    const auto gameInfo = KiddosUI::headerHints(HeaderContext::GameInfo);
    assert(gameInfo.first.icon == HeaderHintIcon::Move);
    assert(gameInfo.second.icon == HeaderHintIcon::A);
    const auto parentSlots = KiddosUI::headerHints(HeaderContext::ParentSlots);
    assert(parentSlots.first.icon == HeaderHintIcon::Move);
    const auto staticInfo = KiddosUI::headerHints(
        HeaderContext::ParentDeviceInfo);
    assert(staticInfo.first.icon == HeaderHintIcon::Move);
    assert(staticInfo.second.icon == HeaderHintIcon::A);
    const auto theme = KiddosUI::headerHints(HeaderContext::ParentAppearance);
    assert(theme.first.icon == HeaderHintIcon::Move);
    assert(theme.second.icon == HeaderHintIcon::A);
    const auto assistance = KiddosUI::headerHints(
        HeaderContext::ParentGameAssistance);
    assert(assistance.first.icon == HeaderHintIcon::Move);
    assert(assistance.second.icon == HeaderHintIcon::A);

    using KiddosInput::Action;
    assert(KiddosInput::fromJoystickButton(0) == Action::Back);
    assert(KiddosInput::fromJoystickButton(1) == Action::Confirm);
    assert(KiddosInput::fromJoystickButton(2) == Action::ParentSettings);
    for (std::uint8_t button = 8; button <= 11; ++button) {
        const auto action = KiddosInput::fromJoystickButton(button);
        assert(action == Action::Up || action == Action::Down ||
               action == Action::Left || action == Action::Right);
    }

    KiddosControl::Event hardwareEvent;
    assert(!KiddosControl::parseEvent("HOME", hardwareEvent));
    assert(KiddosControl::parseEvent("POCKET 1", hardwareEvent));
    assert(hardwareEvent.kind == KiddosControl::EventKind::Pocket &&
           hardwareEvent.value == 1);

    std::array<KiddosThemePalette, 8> palettes{};
    std::array<KiddosUI::BadgePixel, 8> accents{};
    for (int theme = 0; theme < 8; ++theme) {
        palettes[static_cast<std::size_t>(theme)] =
            kiddosThemePalette(theme);
        accents[static_cast<std::size_t>(theme)] =
            KiddosUI::adaptBadgePixel({154, 57, 252, 255},
                palettes[static_cast<std::size_t>(theme)]);
        const auto& accent = palettes[static_cast<std::size_t>(theme)].accent;
        assert(accents[static_cast<std::size_t>(theme)].r == accent.r);
        assert(accents[static_cast<std::size_t>(theme)].g == accent.g);
        assert(accents[static_cast<std::size_t>(theme)].b == accent.b);
        assert(accents[static_cast<std::size_t>(theme)].a == 255);
        if (theme > 0) {
            const auto& previous = accents[static_cast<std::size_t>(theme - 1)];
            assert(accents[static_cast<std::size_t>(theme)].r != previous.r ||
                   accents[static_cast<std::size_t>(theme)].g != previous.g ||
                   accents[static_cast<std::size_t>(theme)].b != previous.b);
        }
    }

    const KiddosUI::BadgePixel white{253, 253, 253, 255};
    const KiddosUI::BadgePixel yellow{254, 224, 3, 255};
    const KiddosUI::BadgePixel cyan{0, 220, 255, 255};
    const KiddosUI::BadgePixel purpleBackground{17, 4, 45, 255};
    const auto same = [](const KiddosUI::BadgePixel& a,
                         const KiddosUI::BadgePixel& b) {
        return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
    };
    assert(same(KiddosUI::adaptBadgePixel(white, palettes[3]), white));
    assert(same(KiddosUI::adaptBadgePixel(yellow, palettes[3]), yellow));
    assert(same(KiddosUI::adaptBadgePixel(cyan, palettes[3]), cyan));
    const auto adaptedBackground = KiddosUI::adaptBadgePixel(
        purpleBackground, palettes[4]);
    assert(adaptedBackground.a == purpleBackground.a);
    assert(!same(adaptedBackground, purpleBackground));
    const KiddosUI::BadgePixel transparent{154, 57, 252, 0};
    assert(same(KiddosUI::adaptBadgePixel(transparent, palettes[7]), transparent));
}
