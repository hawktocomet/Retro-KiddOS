// SPDX-License-Identifier: GPL-3.0-or-later
#include "../ui/SystemControlOverlay.hpp"
#include "../services/VideoPlaybackOverlay.hpp"
#include <cassert>
#include <string>
using namespace std::chrono_literals;

int main() {
    using KiddosUI::SystemControlOverlay;
    using KiddosControl::EventKind;
    SystemControlOverlay overlay;
    const auto now = SystemControlOverlay::Clock::time_point{};
    assert(!overlay.current(now));
    assert(!overlay.update({EventKind::Pocket, 1, 0, false}, now));
    assert(overlay.update({EventKind::Audio, 60, 80, false}, now));
    const auto* card = overlay.current(now);
    assert(card && card->label() == "VOLUME 60%" && card->fillPercent() == 60);
    assert(card->fallbackLabel() == "VOLUME 60% [======----]");
    assert(!overlay.current(now, true));
    assert(overlay.current(now + 1299ms));
    assert(!overlay.current(now + 1300ms));

    // Hardware percent is actual percent, not a fraction of parental max.
    assert(overlay.update({EventKind::Brightness, 70, 0, false}, now + 1000ms));
    card = overlay.current(now + 1500ms);
    assert(card && card->label() == "BRIGHTNESS 70%" && card->fillPercent() == 70);
    const auto events = KiddosServices::renderSystemControlAss(
        *card, KiddosServices::VideoOverlayPalette{});
    assert(events.size() == 4);
    assert(events[1].find("BRIGHTNESS 70%") != std::string::npos);
    assert(events[1].find("pos(360,424)") != std::string::npos);

    assert(overlay.update({EventKind::Audio, 80, 80, true}, now + 1600ms));
    card = overlay.current(now + 1600ms);
    assert(card && card->label() == "MUTED" && card->fillPercent() == 0);
    assert(KiddosServices::renderSystemControlAss(
        *card, KiddosServices::VideoOverlayPalette{}).size() == 3);
    assert(overlay.update({EventKind::Audio, 999, 100, false}, now + 1700ms));
    assert(overlay.current(now + 1700ms)->fillPercent() == 100);
    assert(overlay.update({EventKind::Brightness, -4, 0, false}, now + 1800ms));
    assert(overlay.current(now + 1800ms)->fillPercent() == 0);
    overlay.clear();
    assert(!overlay.current(now + 1800ms));
}
