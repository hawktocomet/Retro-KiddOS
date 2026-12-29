#include "../services/MediaPlaybackGamepad.hpp"
#include "../services/VideoPlaybackOverlay.hpp"

#include <cassert>
#include <chrono>
#include <cstring>
#include <string>

int main() {
    input_event event{};
    event.type = EV_KEY;
    event.value = 1;

    event.code = BTN_EAST;
    assert(KiddosServices::mediaPlaybackActionForEvent(event) ==
           KiddosServices::MediaPlaybackAction::TogglePause);
    assert(std::strcmp(KiddosServices::mpvCommandForMediaPlaybackAction(
                           KiddosServices::mediaPlaybackActionForEvent(event)),
                       R"({"command":["cycle","pause"]})") == 0);

    event.code = BTN_DPAD_LEFT;
    assert(KiddosServices::mediaPlaybackActionForEvent(event) ==
           KiddosServices::MediaPlaybackAction::SeekBackward);
    assert(std::strcmp(KiddosServices::mpvCommandForMediaPlaybackAction(
                           KiddosServices::mediaPlaybackActionForEvent(event)),
                       R"({"command":["seek",-10]})") == 0);
    event.code = BTN_DPAD_RIGHT;
    assert(KiddosServices::mediaPlaybackActionForEvent(event) ==
           KiddosServices::MediaPlaybackAction::SeekForward);
    assert(std::strcmp(KiddosServices::mpvCommandForMediaPlaybackAction(
                           KiddosServices::mediaPlaybackActionForEvent(event)),
                       R"({"command":["seek",10]})") == 0);

    event.code = BTN_SOUTH;
    event.value = 1;
    assert(KiddosServices::mediaPlaybackActionForEvent(event) ==
           KiddosServices::MediaPlaybackAction::None);
    assert(KiddosServices::mpvCommandForMediaPlaybackAction(
               KiddosServices::mediaPlaybackActionForEvent(event)) == nullptr);
    event.value = 2;
    assert(KiddosServices::mediaPlaybackActionForEvent(event) ==
           KiddosServices::MediaPlaybackAction::None);
    event.value = 1;
    event.type = EV_ABS;
    assert(KiddosServices::mediaPlaybackActionForEvent(event) ==
           KiddosServices::MediaPlaybackAction::None);

    const auto fit = KiddosServices::videoPresentationProperties(
        KiddosServices::VideoPresentation::Fit);
    const auto stretch = KiddosServices::videoPresentationProperties(
        KiddosServices::VideoPresentation::Stretch);
    assert(fit.aspectOverride == -1.0 && fit.panscan == 0.0);
    assert(stretch.aspectOverride == 1.0 && stretch.panscan == 0.0);

    using Presentation = KiddosServices::VideoPresentation;
    KiddosServices::VideoPresentationButton yButton;
    input_event y{};
    y.type = EV_KEY;
    y.code = BTN_NORTH;
    y.value = 1;
    assert(yButton.mode() == Presentation::Fit);
    assert(yButton.handleEvent(y));
    assert(yButton.mode() == Presentation::Stretch);
    assert(!yButton.handleEvent(y)); // One mode change per physical press.
    y.value = 2;
    assert(!yButton.handleEvent(y)); // Ignore kernel repeat.
    y.value = 0;
    assert(!yButton.handleEvent(y));
    y.value = 1;
    assert(yButton.handleEvent(y));
    assert(yButton.mode() == Presentation::Fit);
    assert(std::strcmp(KiddosServices::videoPresentationLabel(
                           yButton.mode()), "FIT") == 0);

    assert(KiddosServices::formatVideoTime(65.9) == "1:05");
    assert(KiddosServices::formatVideoTime(3605.0) == "1:00:05");
    assert(KiddosServices::formatVideoTime(-1.0) == "--:--");

    struct ThemeColor { unsigned char r, g, b; };
    struct ThemePalette {
        ThemeColor background, panel, accent, text, muted;
    } sourceTheme{{1, 2, 3}, {4, 5, 6}, {80, 190, 255},
                  {7, 8, 9}, {10, 11, 12}};
    const auto mappedTheme = KiddosServices::videoOverlayPaletteFromTheme(
        sourceTheme);
    assert(mappedTheme.background.r == 1 && mappedTheme.background.b == 3);
    assert(mappedTheme.panel.r == 4 && mappedTheme.panel.b == 6);
    assert(mappedTheme.accent.r == 80 && mappedTheme.accent.g == 190 &&
           mappedTheme.accent.b == 255);
    assert(KiddosServices::videoOverlayAssColor(mappedTheme.accent) ==
           "FFBE50");

    KiddosServices::VideoOverlayState overlay;
    overlay.metadata = {"Movie {One}", "SEASON 01 / EPISODE 02",
                        "/storage/roms/movies/Movie.png", "MOVIE"};
    overlay.positionSeconds = 65.0;
    overlay.durationSeconds = 130.0;
    overlay.hasPosition = true;
    overlay.hasDuration = true;
    overlay.presentation = Presentation::Stretch;
    overlay.paused = true;
    const auto assEvents = KiddosServices::renderVideoOverlayAss(overlay);
    const auto contains = [](const std::vector<std::string>& events,
                             const std::string& needle) {
        return std::any_of(events.begin(), events.end(), [&](const auto& eventText) {
            return eventText.find(needle) != std::string::npos;
        });
    };
    assert(assEvents.size() >= 24);
    assert(contains(assEvents, "Movie \\{One\\}"));
    assert(contains(assEvents, "SEASON 01 / EPISODE 02"));
    assert(contains(assEvents, "STRETCH"));
    assert(contains(assEvents, "PAUSED"));
    assert(contains(assEvents, "1:05"));
    assert(contains(assEvents, "2:10"));
    assert(contains(assEvents, "SEEK"));
    assert(contains(assEvents, "D-PAD"));
    assert(contains(assEvents, "EXIT"));
    assert(contains(assEvents, "HOLD TO EXIT"));
    assert(!contains(assEvents, "L/R"));
    assert(!contains(assEvents, "B EXIT"));
    assert(!contains(assEvents, "HOLD HOME"));
    // A literal B key badge is forbidden; BATTERY is a valid label.
    assert(std::none_of(assEvents.begin(), assEvents.end(), [](const auto& eventText) {
        return eventText.size() >= 2 && eventText.compare(eventText.size() - 2, 2, "}B") == 0;
    }));
    assert(contains(assEvents, "}PLAY"));
    assert(!contains(assEvents, "START+SEL"));
    assert(!contains(assEvents, "x2 EXIT"));
    assert(contains(assEvents, "NO ARTWORK"));
    assert(contains(assEvents, "&HFFBE50&"));
    assert(contains(assEvents, "m 48 510 l 152 510"));
    assert(contains(assEvents, "VIEW"));
    for (const auto& eventText : assEvents)
        assert(eventText.find("\\pos(") == eventText.rfind("\\pos("));
    overlay.paused = false;
    const auto playingEvents = KiddosServices::renderVideoOverlayAss(overlay);
    assert(contains(playingEvents, "PLAYING"));
    assert(contains(playingEvents, "}PAUSE"));

    overlay.metadata.kind = "TELEVISION";
    const auto televisionEvents =
        KiddosServices::renderVideoOverlayAss(overlay);
    assert(contains(televisionEvents, "D-PAD"));
    assert(contains(televisionEvents, "SEEK"));
    assert(contains(televisionEvents, "L/R"));
    assert(contains(televisionEvents, "EPISODE"));
    assert(contains(televisionEvents, "HOLD TO EXIT"));
    const auto faded = KiddosServices::renderVideoOverlayAss(overlay, 0.0);
    assert(contains(faded, R"(\alpha&HFF&)") ||
           contains(faded, R"(\1a&HFF&)") );

    overlay.selectHoldActive = true;
    overlay.selectHoldPercent = 50;
    const auto holdEvents = KiddosServices::renderVideoOverlayAss(overlay);
    assert(contains(holdEvents, "HOLD SELECT FOR HOME"));
    assert(contains(holdEvents, "m 287 444"));

    overlay.selectHoldActive = false; // Early release hides the hold card.
    overlay.selectHoldPercent = 0;
    const auto cancelledHoldEvents =
        KiddosServices::renderVideoOverlayAss(overlay);
    assert(!contains(cancelledHoldEvents, "HOLD SELECT FOR HOME"));

    using Controls = KiddosServices::MediaPlaybackControls;
    using Clock = Controls::Clock;
    const auto start = Clock::time_point{};
    Controls controls;
    input_event bButton{};
    bButton.type = EV_KEY;
    bButton.code = BTN_SOUTH;
    bButton.value = 1;
    assert(controls.handleEvent(bButton, start) ==
           KiddosServices::MediaPlaybackAction::None);
    bButton.value = 2;
    assert(controls.handleEvent(bButton, start + std::chrono::milliseconds(40)) ==
           KiddosServices::MediaPlaybackAction::None);
    bButton.value = 0;
    assert(controls.handleEvent(bButton, start + std::chrono::milliseconds(80)) ==
           KiddosServices::MediaPlaybackAction::None);
    bButton.value = 1;
    assert(controls.handleEvent(bButton, start + std::chrono::milliseconds(100)) ==
           KiddosServices::MediaPlaybackAction::None);
    input_event playPause{};
    playPause.type = EV_KEY;
    playPause.code = BTN_EAST;
    playPause.value = 1;
    assert(controls.handleEvent(playPause, start) ==
           KiddosServices::MediaPlaybackAction::TogglePause);
    input_event heldLeft{};
    heldLeft.type = EV_KEY;
    heldLeft.code = BTN_DPAD_LEFT;
    heldLeft.value = 1;
    assert(controls.handleEvent(heldLeft, start) ==
           KiddosServices::MediaPlaybackAction::SeekBackward);
    assert(controls.hasHeldSeek());
    assert(controls.repeatIfDue(start + std::chrono::milliseconds(399)) ==
           KiddosServices::MediaPlaybackAction::None);
    assert(controls.repeatIfDue(start + std::chrono::milliseconds(400)) ==
           KiddosServices::MediaPlaybackAction::SeekBackward);
    heldLeft.value = 2;
    assert(controls.handleEvent(heldLeft, start + std::chrono::milliseconds(450)) ==
           KiddosServices::MediaPlaybackAction::None);
    heldLeft.value = 1;
    assert(controls.handleEvent(heldLeft, start + std::chrono::milliseconds(450)) ==
           KiddosServices::MediaPlaybackAction::None);
    assert(controls.repeatIfDue(start + std::chrono::milliseconds(600)) ==
           KiddosServices::MediaPlaybackAction::SeekBackward);
    heldLeft.value = 0;
    assert(controls.handleEvent(heldLeft, start + std::chrono::milliseconds(610)) ==
           KiddosServices::MediaPlaybackAction::None);
    assert(!controls.hasHeldSeek());
    assert(controls.repeatIfDue(start + std::chrono::seconds(5)) ==
           KiddosServices::MediaPlaybackAction::None);

    input_event heldRight{};
    heldRight.type = EV_KEY;
    heldRight.code = BTN_DPAD_RIGHT;
    heldRight.value = 1;
    assert(controls.handleEvent(heldRight, start + std::chrono::seconds(6)) ==
           KiddosServices::MediaPlaybackAction::SeekForward);
    assert(controls.repeatIfDue(start + std::chrono::milliseconds(6399)) ==
           KiddosServices::MediaPlaybackAction::None);
    assert(controls.repeatIfDue(start + std::chrono::milliseconds(6400)) ==
           KiddosServices::MediaPlaybackAction::SeekForward);
    controls.clearHeldSeek();
    assert(!controls.hasHeldSeek());
    assert(controls.repeatIfDue(start + std::chrono::seconds(20)) ==
           KiddosServices::MediaPlaybackAction::None);
}
