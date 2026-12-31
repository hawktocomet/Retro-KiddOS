// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../input/SelectHoldMonitor.hpp"
#include "../ui/GameplaySelectHoldCard.hpp"
#include "../ui/SelectHoldOverlaySpec.hpp"

#include <cassert>
#include <chrono>

int main() {
    using Policy = KiddosInput::SelectHoldPolicy;
    using namespace std::chrono_literals;
    const Policy::TimePoint start{};
    Policy policy;
    input_event select{};
    select.type = EV_KEY;
    select.code = Policy::selectEventCode;
    select.value = 1;
    policy.observeEvent(select, start);
    assert(policy.selectDown());
    assert(!policy.overlayActive(start + 299ms));
    assert(policy.overlayActive(start + 300ms));
    const auto beforeOverlay = policy.overlayState(start + 299ms);
    assert(!beforeOverlay.visible && beforeOverlay.percent == 0);
    const auto activatedOverlay = policy.overlayState(start + 300ms);
    assert(activatedOverlay.visible && activatedOverlay.percent == 15);
    assert(policy.progressPercent(start + 500ms) == 25);
    assert(KiddosUI::selectHoldOverlayPage(
        policy.progressPercent(start + 500ms),
        policy.overlayActive(start + 500ms)) == 3);
    assert(!policy.pollHomeRequest(start + 1999ms));
    assert(policy.pollHomeRequest(start + 2000ms));
    assert(!policy.pollHomeRequest(start + 2400ms));
    assert(policy.triggered());
    assert(!policy.overlayActive(start + 2000ms));

    select.value = 2;
    policy.observeEvent(select, start + 2500ms);
    assert(policy.selectDown());
    assert(!policy.pollHomeRequest(start + 2600ms));

    select.value = 0;
    policy.observeEvent(select, start + 2700ms);
    assert(!policy.selectDown());
    assert(!policy.triggered());
    assert(policy.progressPercent(start + 2700ms) == 0);
    assert(!policy.pollHomeRequest(start + 4700ms));

    select.value = 1;
    policy.observeEvent(select, start + 3000ms);
    assert(policy.progressPercent(start + 3000ms) == 0);
    assert(!policy.pollHomeRequest(start + 4999ms));
    assert(policy.pollHomeRequest(start + 5000ms));

    Policy shortPress;
    select.value = 1;
    shortPress.observeEvent(select, start);
    assert(!shortPress.overlayActive(start + 99ms));
    select.value = 0;
    shortPress.observeEvent(select, start + 100ms);
    assert(!shortPress.overlayActive(start + 100ms));
    assert(!shortPress.pollHomeRequest(start + 3000ms));
    assert(shortPress.progressPercent(start + 3000ms) == 0);
    assert(KiddosUI::selectHoldOverlayPage(
        shortPress.progressPercent(start + 3000ms),
        shortPress.overlayActive(start + 3000ms)) == 0);

    Policy partialAndRepeated;
    select.value = 1;
    partialAndRepeated.observeEvent(select, start);
    assert(!partialAndRepeated.overlayActive(start + 299ms));
    assert(partialAndRepeated.overlayActive(start + 300ms));
    assert(partialAndRepeated.progressPercent(start + 700ms) == 35);
    select.value = 0;
    partialAndRepeated.observeEvent(select, start + 700ms);
    const auto cancelledOverlay =
        partialAndRepeated.overlayState(start + 700ms);
    assert(!cancelledOverlay.visible && cancelledOverlay.percent == 0);
    assert(!partialAndRepeated.overlayActive(start + 700ms));
    assert(partialAndRepeated.progressPercent(start + 700ms) == 0);
    select.value = 1;
    partialAndRepeated.observeEvent(select, start + 800ms);
    select.value = 2;
    partialAndRepeated.observeEvent(select, start + 900ms);
    assert(partialAndRepeated.selectDown());
    assert(!partialAndRepeated.overlayActive(start + 1099ms));
    assert(partialAndRepeated.overlayActive(start + 1100ms));
    assert(partialAndRepeated.progressPercent(start + 1100ms) == 15);
    const auto freshOverlay =
        partialAndRepeated.overlayState(start + 1100ms);
    assert(freshOverlay.visible && freshOverlay.percent == 15);
    assert(KiddosUI::selectHoldOverlayPage(
        partialAndRepeated.progressPercent(start + 1100ms),
        partialAndRepeated.overlayActive(start + 1100ms)) == 2);
    select.value = 0;
    partialAndRepeated.observeEvent(select, start + 1200ms);
    assert(KiddosUI::selectHoldOverlayPage(
        partialAndRepeated.progressPercent(start + 1200ms),
        partialAndRepeated.overlayActive(start + 1200ms)) == 0);

    // Two short taps cannot inherit the previous logical or rendered state.
    Policy shortTapSequence;
    select.value = 1;
    shortTapSequence.observeEvent(select, start);
    select.value = 0;
    shortTapSequence.observeEvent(select, start + 80ms);
    select.value = 1;
    shortTapSequence.observeEvent(select, start + 140ms);
    assert(!shortTapSequence.overlayActive(start + 439ms));
    select.value = 0;
    shortTapSequence.observeEvent(select, start + 220ms);
    assert(!shortTapSequence.overlayActive(start + 1000ms));

    Policy simultaneous;
    select.value = 1;
    simultaneous.observeEvent(select, start);
    input_event startButton{};
    startButton.type = EV_KEY;
    startButton.code = BTN_TRIGGER_HAPPY2;
    startButton.value = 1;
    simultaneous.observeEvent(startButton, start + 10ms);
    assert(simultaneous.pollHomeRequest(start + 2000ms));

    assert(KiddosInput::selectHoldProgressMessage(0) ==
           "HOLD SELECT FOR HOME  [----------]");
    assert(KiddosInput::selectHoldProgressMessage(50) ==
           "HOLD SELECT FOR HOME  [#####-----]");
    assert(KiddosInput::selectHoldProgressMessage(100) ==
           "HOLD SELECT FOR HOME  [##########]");
    assert(KiddosInput::selectHoldProgressMessage(150) ==
           "HOLD SELECT FOR HOME  [##########]");
    assert(KiddosUI::selectHoldOverlayFillWidth(0) == 0);
    assert(KiddosUI::selectHoldOverlayFillWidth(50) == 76);
    assert(KiddosUI::selectHoldOverlayFillWidth(100) == 152);
    assert(KiddosUI::selectHoldOverlayFrame(0) == 1);
    assert(KiddosUI::selectHoldOverlayFrame(5) == 1);
    assert(KiddosUI::selectHoldOverlayFrame(10) == 2);
    assert(KiddosUI::selectHoldOverlayFrame(50) == 6);
    assert(KiddosUI::selectHoldOverlayFrame(100) == 11);
    assert(KiddosUI::selectHoldOverlayPage(0, false) == 0);
    assert(KiddosUI::selectHoldOverlayPage(0, true) == 1);
    assert(KiddosUI::selectHoldOverlayPage(50, true) == 6);
    assert(KiddosUI::selectHoldOverlayPage(100, true) == 11);
    assert(KiddosUI::selectHoldOverlayNextPage(0) == 1);
    assert(KiddosUI::selectHoldOverlayNextPage(10) == 11);
    assert(KiddosUI::selectHoldOverlayNextPage(11) == 0);
    assert(KiddosUI::kSelectHoldOverlayUpdateMilliseconds == 50);
    assert(KiddosUI::kSelectHoldOverlayFrameCount == 12);
    constexpr unsigned maxReleaseSteps =
        KiddosUI::kSelectHoldOverlayFrameCount - 1;
    assert(KiddosUI::kSelectHoldOverlayMaxResetMilliseconds == 550);
    assert(maxReleaseSteps * KiddosUI::kSelectHoldOverlayUpdateMilliseconds ==
           KiddosUI::kSelectHoldOverlayMaxResetMilliseconds);
    unsigned releasedOverlayPage =
        KiddosUI::selectHoldOverlayPage(90, true);
    unsigned releaseTransitions = 0;
    while (releasedOverlayPage != KiddosUI::selectHoldOverlayPage(0, false) &&
           releaseTransitions < KiddosUI::kSelectHoldOverlayFrameCount) {
        releasedOverlayPage =
            KiddosUI::selectHoldOverlayNextPage(releasedOverlayPage);
        ++releaseTransitions;
    }
    assert(releasedOverlayPage == 0);
    assert(releaseTransitions == 2);
    releasedOverlayPage = KiddosUI::selectHoldOverlayPage(10, true);
    releaseTransitions = 0;
    while (releasedOverlayPage != 0 &&
           releaseTransitions < KiddosUI::kSelectHoldOverlayFrameCount) {
        releasedOverlayPage =
            KiddosUI::selectHoldOverlayNextPage(releasedOverlayPage);
        ++releaseTransitions;
    }
    assert(releasedOverlayPage == 0);
    assert(releaseTransitions == 10);
    KiddosUI::SelectHoldOverlaySequence overlaySequence;
    assert(overlaySequence.atBasePage());
    assert(overlaySequence.updateHoldVisibility(true));
    overlaySequence.requestPage(8);
    assert(overlaySequence.needsAdvance());
    assert(overlaySequence.nextPage() == 1);
    // A single command is sent per target display interval. A release changes
    // the destination to page zero; no new hold becomes visible until the ring
    // has returned to that page.
    overlaySequence.recordAdvance();
    overlaySequence.requestPage(0);
    assert(overlaySequence.currentPage() == 1);
    assert(overlaySequence.targetPage() == 0);
    assert(!overlaySequence.updateHoldVisibility(false));
    unsigned scheduledSteps = 1;
    while (overlaySequence.needsAdvance() &&
           scheduledSteps < KiddosUI::kSelectHoldOverlayFrameCount) {
        overlaySequence.recordAdvance();
        ++scheduledSteps;
        if (!overlaySequence.atBasePage())
            assert(!overlaySequence.updateHoldVisibility(true));
    }
    assert(overlaySequence.atBasePage());
    assert(scheduledSteps == 12);
    assert(overlaySequence.updateHoldVisibility(true));
    // A consecutive hold starts at page zero and cannot inherit page eight.
    overlaySequence.requestPage(2);
    assert(overlaySequence.currentPage() == 0);
    assert(overlaySequence.nextPage() == 1);
    overlaySequence.recordAdvance();
    assert(overlaySequence.updateHoldVisibility(true));
    overlaySequence.recordAdvance();
    assert(overlaySequence.currentPage() == 2);
    assert(KiddosUI::kSelectHoldOverlayLabel ==
           std::string("HOLD SELECT FOR HOME"));

    KiddosInput::SelectHoldMonitor monitor;
    assert(!monitor.selectDown());
    assert(!monitor.triggered());
    assert(!monitor.anyButtonDown());

    // Entering Pocket Mode cancels the current hold and stops the overlay.
    Policy pocketHold;
    KiddosInput::SelectHoldEventGate pocketGate;
    select.value = 1;
    assert(!pocketGate.ignoreEvent(select.value));
    pocketHold.observeEvent(select, start);
    assert(pocketHold.overlayState(start + 500ms).visible);
    pocketGate.update(false, true);
    assert(!pocketHold.pollHomeRequest(start + 500ms, false));
    const auto pocketOverlay = pocketHold.overlayState(start + 1500ms, false);
    assert(!pocketOverlay.visible && pocketOverlay.percent == 0);
    assert(!pocketHold.selectDown());
    assert(!pocketHold.pollHomeRequest(start + 4000ms, false));

    // A Select press made in Pocket Mode is ignored. Releasing it there clears
    // the gate, and a new press after wake starts a fresh two-second interval.
    select.value = 1;
    assert(pocketGate.ignoreEvent(select.value));
    assert(!pocketHold.pollHomeRequest(start + 2100ms, false));
    pocketGate.update(false, true);
    select.value = 0;
    assert(pocketGate.ignoreEvent(select.value));
    pocketHold.observeEvent(select, start + 2200ms);
    pocketGate.update(false, false);
    pocketGate.update(false, false); // leaving Pocket Mode transition frame
    pocketGate.update(true, false);
    select.value = 1;
    assert(!pocketGate.ignoreEvent(select.value));
    pocketHold.observeEvent(select, start + 3000ms);
    assert(!pocketHold.overlayState(start + 3299ms).visible);
    assert(pocketHold.overlayState(start + 3300ms).visible);
    assert(!pocketHold.pollHomeRequest(start + 4999ms));
    assert(pocketHold.pollHomeRequest(start + 5000ms));

    // If Select remains physically held while leaving Pocket Mode, it cannot
    // inherit the old hold. It must be released and pressed again.
    Policy heldAcrossPocket;
    KiddosInput::SelectHoldEventGate heldGate;
    select.value = 1;
    heldAcrossPocket.observeEvent(select, start);
    heldGate.update(false, true);
    assert(!heldAcrossPocket.pollHomeRequest(start + 900ms, false));
    heldGate.update(false, true);
    heldGate.update(true, true);
    assert(heldGate.ignoreEvent(1));
    assert(!heldAcrossPocket.pollHomeRequest(start + 5000ms));
    assert(heldGate.ignoreEvent(0));
    select.value = 0;
    heldAcrossPocket.observeEvent(select, start + 5100ms);
    heldGate.update(true, false);
    select.value = 1;
    assert(!heldGate.ignoreEvent(1));
    heldAcrossPocket.observeEvent(select, start + 5200ms);
    assert(!heldAcrossPocket.pollHomeRequest(start + 7199ms));
    assert(heldAcrossPocket.pollHomeRequest(start + 7200ms));

    // RetroArch's dynamic system card advances directly and is removed on the
    // first release update. A later hold publishes a fresh zeroed bar.
    KiddosUI::GameplaySelectHoldCardState gameCard;
    using CardAction = KiddosUI::GameplaySelectHoldCardAction;
    assert(gameCard.update(true, 0) == CardAction::Publish);
    assert(gameCard.visible() && gameCard.percent() == 0);
    assert(gameCard.update(true, 4) == CardAction::None);
    assert(gameCard.update(true, 5) == CardAction::Publish);
    assert(gameCard.percent() == 5);
    assert(gameCard.update(true, 100) == CardAction::Publish);
    assert(gameCard.percent() == 100);
    assert(gameCard.update(false, 100) == CardAction::Clear);
    assert(!gameCard.visible() && gameCard.percent() == 0);
    assert(gameCard.update(false, 0) == CardAction::None);
    assert(gameCard.update(true, 0) == CardAction::Publish);
    assert(gameCard.percent() == 0);
}
