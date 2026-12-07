#include "MotionTimeline.h"

#include <cmath>
#include <iostream>
#include <stdexcept>

namespace
{
using llp::motion::Frame;
using llp::motion::MotionTimeline;

int passed = 0;

void Require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

void Pass(const char* name)
{
    ++passed;
    std::cout << "PASS " << name << "\n";
}

void TestVisibilityUsesApprovedDurationsAndEasing()
{
    MotionTimeline timeline;
    timeline.Reset(false, 0.0);
    timeline.SetVisible(true, 0.0);
    Require(timeline.VisibilityDurationMs(true) >= 140 && timeline.VisibilityDurationMs(true) <= 180,
        "Open duration escaped the approved 140-180 ms window.");
    Require(timeline.VisibilityDurationMs(false) >= 120 && timeline.VisibilityDurationMs(false) <= 160,
        "Close duration escaped the approved 120-160 ms window.");
    const Frame first = timeline.Sample(0.0);
    const Frame middle = timeline.Sample(85.0);
    const Frame last = timeline.Sample(180.0);
    Require(first.opacity == 0.0 && first.offsetYDip > 0.0,
        "Open animation did not start transparent and slightly elevated.");
    Require(middle.opacity > first.opacity && middle.opacity < 1.0,
        "Open easing did not produce a continuous intermediate opacity.");
    Require(last.opacity == 1.0 && last.offsetYDip == 0.0 && !last.active,
        "Open animation did not settle at an idle, aligned frame.");
    Pass("MotionTimeline_VisibilityUsesApprovedDurationsAndEasing");
}

void TestReverseKeepsCurrentProgressWithoutStaleQueue()
{
    MotionTimeline timeline;
    timeline.Reset(false, 0.0);
    timeline.SetVisible(true, 0.0);
    const double beforeReverse = timeline.Sample(70.0).opacity;
    timeline.SetVisible(false, 70.0);
    const Frame reversed = timeline.Sample(70.0);
    Require(std::abs(reversed.opacity - beforeReverse) < 0.0001,
        "Reversing visibility jumped instead of continuing from the current frame.");
    Require(!reversed.targetVisible && reversed.active,
        "Reverse close did not replace the stale open target immediately.");
    timeline.SetVisible(true, 110.0);
    const Frame reopened = timeline.Sample(110.0);
    Require(std::abs(reopened.opacity - timeline.Sample(110.0).opacity) < 0.0001,
        "Reopening did not preserve the latest in-flight progress.");
    Require(reopened.targetVisible && reopened.active,
        "Repeated toggle lost the latest visibility target.");
    Pass("MotionTimeline_ReverseKeepsCurrentProgressWithoutStaleQueue");
}

void TestFocusAndPressAreIndependentAndBounded()
{
    MotionTimeline timeline;
    timeline.Reset(true, 0.0);
    timeline.SetFocus(false, 0.0);
    timeline.Press(10.0);
    const Frame frame = timeline.Sample(30.0);
    Require(timeline.FocusDurationMs() >= 80 && timeline.FocusDurationMs() <= 120,
        "Focus duration escaped the approved 80-120 ms window.");
    Require(timeline.PressDurationMs() >= 60 && timeline.PressDurationMs() <= 90,
        "Press duration escaped the approved 60-90 ms window.");
    Require(frame.focus < 1.0 && frame.press > 0.0 && frame.press < 1.0,
        "Focus and press channels did not animate independently.");
    Require(frame.focusScale >= 1.0 && frame.focusScale <= 1.015,
        "Focus scale exceeded the 1.015 product cap.");
    Require(timeline.Sample(100.0).press == 0.0,
        "Press pulse did not settle without a lingering timer.");
    Pass("MotionTimeline_FocusAndPressAreIndependentAndBounded");
}

void TestReducedMotionRemovesSpatialMotionAndShortensFades()
{
    MotionTimeline timeline(true);
    timeline.Reset(false, 0.0);
    timeline.SetVisible(true, 0.0);
    Require(timeline.VisibilityDurationMs(true) <= 100 && timeline.VisibilityDurationMs(false) <= 100,
        "Reduced motion did not shorten visibility fades to at most 100 ms.");
    const Frame frame = timeline.Sample(30.0);
    Require(frame.offsetYDip == 0.0 && frame.focusScale == 1.0,
        "Reduced motion retained spatial or scale movement.");
    Require(frame.opacity > 0.0 && frame.opacity < 1.0,
        "Reduced motion removed the useful opacity fade entirely.");
    Pass("MotionTimeline_ReducedMotionRemovesSpatialMotionAndShortensFades");
}

void TestOpticalPressUsesContinuousHeldAndReleasedEasingThenIdles()
{
    MotionTimeline timeline;
    timeline.Reset(true, 100.0);
    timeline.SetOpticalPress(true, 100.0);
    Require(timeline.Sample(100.0).opticalPress == 0.0 && timeline.IsActive(100.0),
        "Optical press did not start continuously from zero.");
    Require(std::abs(timeline.Sample(135.0).opticalPress - .875) < .000001,
        "Optical press did not use 70 ms EaseOutCubic.");
    Require(timeline.IsActive(169.0) && timeline.Sample(170.0).opticalPress == 1.0 && !timeline.IsActive(170.0),
        "Held optical press did not settle at one without an active timer.");
    timeline.SetOpticalPress(true, 200.0);
    Require(timeline.Sample(200.0).opticalPress == 1.0 && !timeline.IsActive(200.0),
        "Repeated held input restarted a settled optical press.");
    timeline.SetOpticalPress(false, 200.0);
    Require(timeline.Sample(200.0).opticalPress == 1.0 && timeline.IsActive(200.0),
        "Optical release jumped at the transition boundary.");
    Require(std::abs(timeline.Sample(250.0).opticalPress - .125) < .000001,
        "Optical release did not use 100 ms EaseOutCubic.");
    Require(timeline.IsActive(299.0) && timeline.Sample(300.0).opticalPress == 0.0 && !timeline.IsActive(300.0),
        "Released optical press retained a value or active timer.");
    Pass("MotionTimeline_OpticalPressHeldReleaseEasingAndIdle");
}

void TestOpticalPressReversesContinuouslyWithoutRepeatRestart()
{
    MotionTimeline timeline;
    timeline.Reset(true, 0.0);
    timeline.SetOpticalPress(true, 0.0);
    const double pressed = timeline.Sample(20.0).opticalPress;
    Require(pressed > 0.0 && pressed < 1.0, "Early optical press had no intermediate value.");
    timeline.SetOpticalPress(false, 20.0);
    Require(std::abs(timeline.Sample(20.0).opticalPress - pressed) < .000001,
        "Reversing optical press to release was discontinuous.");
    const double released = timeline.Sample(60.0).opticalPress;
    Require(released > 0.0 && released < pressed, "Early optical release did not decrease continuously.");
    timeline.SetOpticalPress(true, 60.0);
    Require(std::abs(timeline.Sample(60.0).opticalPress - released) < .000001,
        "Reversing optical release to press was discontinuous.");
    timeline.SetOpticalPress(true, 80.0);
    Require(timeline.Sample(130.0).opticalPress == 1.0 && !timeline.IsActive(130.0),
        "Repeated held event restarted the 70 ms transition.");
    Pass("MotionTimeline_OpticalPressReverseAndRepeatedInputStayContinuous");
}

void TestOpticalPressResetAndHiddenStateCancelTheChannel()
{
    MotionTimeline timeline;
    timeline.Reset(true, 0.0);
    timeline.SetOpticalPress(true, 0.0);
    timeline.Reset(true, 20.0);
    Require(timeline.Sample(20.0).opticalPress == 0.0 && !timeline.IsActive(20.0),
        "Visible reset retained optical press or its timer.");
    timeline.SetOpticalPress(true, 30.0);
    timeline.SetVisible(false, 50.0);
    Require(timeline.Sample(50.0).opticalPress == 0.0,
        "Hide did not immediately clear optical press.");
    timeline.SetOpticalPress(true, 60.0);
    Require(timeline.Sample(60.0).opticalPress == 0.0 && !timeline.IsActive(190.0),
        "Hidden optical press recreated a timer after the close transition.");
    timeline.Reset(false, 200.0);
    timeline.SetVisible(true, 200.0);
    Require(timeline.Sample(370.0).opticalPress == 0.0 && !timeline.IsActive(370.0),
        "Reopen resurrected the canceled optical press.");
    Pass("MotionTimeline_OpticalPressResetHideAndReopenDoNotRetainWork");
}

void TestReducedMotionDisablesOpticalPressWithoutResumingOldWork()
{
    MotionTimeline timeline(true);
    timeline.Reset(true, 0.0);
    timeline.SetOpticalPress(true, 0.0);
    Require(timeline.Sample(35.0).opticalPress == 0.0 && !timeline.IsActive(35.0),
        "Reduced motion started an optical press timer.");
    timeline.SetReducedMotion(false);
    timeline.SetOpticalPress(true, 100.0);
    Require(timeline.Sample(120.0).opticalPress > 0.0, "Normal motion did not re-enable optical press.");
    timeline.SetReducedMotion(true);
    Require(timeline.Sample(120.0).opticalPress == 0.0 && !timeline.IsActive(120.0),
        "Changing to reduced motion retained in-flight optical press.");
    timeline.SetReducedMotion(false);
    Require(timeline.Sample(130.0).opticalPress == 0.0 && !timeline.IsActive(130.0),
        "Leaving reduced motion resurrected an old optical press target.");
    Pass("MotionTimeline_ReducedMotionCancelsOpticalPressWithoutTimer");
}

void TestOpticalPressDoesNotChangeLegacyPulseOrOtherFrameChannels()
{
    for (const bool reduced : {false, true})
    {
        MotionTimeline baseline(reduced), optical(reduced);
        baseline.Reset(true, 0.0);
        optical.Reset(true, 0.0);
        baseline.SetFocus(false, 0.0);
        optical.SetFocus(false, 0.0);
        baseline.Press(10.0);
        optical.Press(10.0);
        optical.SetOpticalPress(true, 10.0);
        for (const double nowMs : {10.0, 30.0, 46.0, 70.0, 82.0, 100.0})
        {
            const Frame old = baseline.Sample(nowMs), current = optical.Sample(nowMs);
            Require(current.opacity == old.opacity && current.offsetYDip == old.offsetYDip
                    && current.overlayOpacity == old.overlayOpacity && current.focus == old.focus
                    && current.press == old.press && current.focusScale == old.focusScale
                    && current.targetVisible == old.targetVisible,
                "Optical press altered an existing visibility/focus/press/overlay channel.");
        }
        optical.SetOpticalPress(false, 110.0);
        Require(optical.Sample(110.0).press == 0.0 && baseline.Sample(110.0).press == 0.0,
            "Optical release triggered or prolonged the legacy press pulse.");
    }
    Pass("MotionTimeline_OpticalPressIsIndependentOfAllLegacyFrameChannels");
}
}

int main()
{
    try
    {
        TestVisibilityUsesApprovedDurationsAndEasing();
        TestReverseKeepsCurrentProgressWithoutStaleQueue();
        TestFocusAndPressAreIndependentAndBounded();
        TestReducedMotionRemovesSpatialMotionAndShortensFades();
        TestOpticalPressUsesContinuousHeldAndReleasedEasingThenIdles();
        TestOpticalPressReversesContinuouslyWithoutRepeatRestart();
        TestOpticalPressResetAndHiddenStateCancelTheChannel();
        TestReducedMotionDisablesOpticalPressWithoutResumingOldWork();
        TestOpticalPressDoesNotChangeLegacyPulseOrOtherFrameChannels();
        std::cout << passed << "/9 tests passed\n";
        return passed == 9 ? 0 : 1;
    }
    catch (const std::exception& exception)
    {
        std::cerr << "FAIL " << exception.what() << "\n";
        return 1;
    }
}
