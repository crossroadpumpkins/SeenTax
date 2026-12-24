#include "pch.h"
#include "PointerController.h"

#include <algorithm>
#include <cmath>
#include <ranges>
#include <utility>

namespace seentax
{
    namespace
    {
        constexpr std::chrono::milliseconds kHistoryLength{ 500 };
        constexpr float kShortestFrame = 0.005f;
        constexpr float kLongestFrame = 0.1f;
        constexpr float kFrameAveraging = 0.1f;
        constexpr std::chrono::milliseconds kLongestRefresh{ 50 };

        float Blend(float seconds, std::chrono::milliseconds timeConstant)
        {
            return 1.0f - std::exp(-seconds / std::chrono::duration<float>(timeConstant).count());
        }

        float HandSpeed(const PointerSample& sample)
        {
            return std::hypot(sample.velocity.x, sample.velocity.y) * sample.activeAreaSize;
        }

        // The last position moved on along the hand's speed, for at most kMaxPrediction.
        Point2 Predict(const PointerSample& sample, SteadyTime now)
        {
            using Controller = PointerController;
            const float fadeIn = std::clamp((HandSpeed(sample) - Controller::kPredictionStartSpeed) /
                                                (Controller::kPredictionFullSpeed - Controller::kPredictionStartSpeed),
                                            0.0f, 1.0f);
            const auto ahead = std::clamp<SteadyTime::duration>(now - sample.capturedAt, SteadyTime::duration::zero(), Controller::kMaxPrediction);
            const float seconds = std::chrono::duration<float>(ahead).count() * fadeIn;
            return { sample.position.x + sample.velocity.x * seconds, sample.position.y + sample.velocity.y * seconds };
        }
    }

    PointerCommand PointerController::Update(std::optional<PointerSample> sample, SteadyTime now)
    {
        auto command = Decide(std::move(sample), now);
        if (command.moveTo)
        {
            m_sent = command.moveTo;
            m_sentAt = now;
        }
        return command;
    }

    PointerCommand PointerController::Decide(std::optional<PointerSample> sample, SteadyTime now)
    {
        if (sample)
        {
            Remember(*sample);
            TrackPinch(*sample);
        }
        if (m_history.empty())
        {
            return {};
        }
        if (now - m_history.back().capturedAt > kSampleTimeout)
        {
            m_history.back().handPresent = false; // also lets go of a held button
            m_history.back().pinched = {};
            m_history.back().fist = false;
            m_history.back().nearlyFist = false;
        }

        const PointerSample& latest = m_history.back();
        if (FistTakesOver(latest))
        {
            return Start(Trigger::Fist, latest, now);
        }
        const auto elapsed = now - m_stateSince;

        switch (m_state)
        {
        case State::Following:
        {
            if (const auto trigger = StartingTrigger(latest))
            {
                return Start(*trigger, latest, now);
            }
            return Follow(latest, now);
        }

        case State::FirstPinch:
            if (!latest.handPresent)
            {
                return Cancel(now);
            }
            if (!StillClosed(latest))
            {
                if (ActionFor(Gesture::DoubleTap))
                {
                    Enter(State::WaitingForSecondPinch, now);
                    return {};
                }
                return Perform(Gesture::Tap, now);
            }
            if (m_trigger != Trigger::Fist && MovedAway(latest))
            {
                return ActionFor(Gesture::Move) ? StartScroll(now) : StartHold(true, latest, now);
            }
            return elapsed > MaxTapDuration() ? StartHold(false, latest, now) : PointerCommand{};

        case State::LongPress:
            return WhileLongPressed(latest, now);

        case State::WaitingForSecondPinch:
            if (SecondPinchStarted(latest))
            {
                BeginPinch(latest);
                Enter(State::SecondPinch, now);
                return {};
            }
            if (!latest.handPresent || elapsed >= DoubleTapWindow())
            {
                return Perform(Gesture::Tap, now); // the tap was complete, so it clicks even if the hand left
            }
            return {};

        case State::SecondPinch:
            if (!latest.handPresent)
            {
                return Cancel(now);
            }
            if (!StillClosed(latest))
            {
                return Perform(Gesture::DoubleTap, now);
            }
            return elapsed > MaxTapDuration() ? Ignore(GestureEvent::HeldTooLong, latest, now) : PointerCommand{};

        case State::Holding:
        case State::Dragging:
            return WhileHeld(latest, now);

        case State::IgnoringPinch:
            if (m_trigger == Trigger::Fist ? HandOpen(latest) : !Closed(latest))
            {
                Enter(State::Following, now);
            }
            return Follow(latest, now);

        case State::Scrolling:
            return WhileScrolling(latest, now);

        case State::AfterScroll:
            return WaitForArea(latest, now);
        }
        return {};
    }

    bool PointerController::Active() const
    {
        return m_state != State::Following || (!m_history.empty() && m_history.back().handPresent);
    }

    bool PointerController::FollowsMovingHand() const
    {
        return !m_history.empty() && m_history.back().handPresent && CursorFollowsHand() && HandSpeed(m_history.back()) >= kMovingHandSpeed;
    }

    OngoingGesture PointerController::Ongoing() const
    {
        switch (m_state)
        {
        case State::LongPress:
            return OngoingGesture::LongPress;
        case State::Holding:
            return OngoingGesture::Holding;
        case State::Dragging:
            return OngoingGesture::Dragging;
        case State::Scrolling:
            return OngoingGesture::Scrolling;
        default:
            return OngoingGesture::None;
        }
    }

    PointerCommand PointerController::Follow(const PointerSample& latest, SteadyTime now)
    {
        if (!latest.handPresent)
        {
            return {};
        }
        return { Glide(Predict(latest, now), latest, now) };
    }

    Point2 PointerController::Glide(Point2 goal, const PointerSample& latest, SteadyTime now)
    {
        if (latest.capturedAt != m_glideSample)
        {
            m_glideSample = latest.capturedAt;
            const auto sinceSent = now - m_sentAt;
            const bool continuing = m_sent && sinceSent < kMaxGlideGap;
            m_glideFrom = continuing ? *m_sent : goal;
            m_glideStart = continuing && sinceSent <= kLongestRefresh ? m_sentAt : now;
        }
        const float elapsed = std::chrono::duration<float>(now - m_glideStart).count();
        const float progress = std::clamp(elapsed / (kGlideFrames * m_frameSeconds), 0.0f, 1.0f);
        return { m_glideFrom.x + (goal.x - m_glideFrom.x) * progress, m_glideFrom.y + (goal.y - m_glideFrom.y) * progress };
    }

    std::optional<Trigger> PointerController::StartingTrigger(const PointerSample& sample) const
    {
        if (sample.fist && Uses(Trigger::Fist))
        {
            return Trigger::Fist;
        }
        if (sample.pinched && Uses(Trigger::IndexPinch))
        {
            return Trigger::IndexPinch;
        }
        return std::nullopt;
    }

    bool PointerController::Uses(Trigger trigger) const
    {
        return std::ranges::any_of(m_gestures[SlotOf(trigger)], [](const std::optional<PointerAction>& action) { return action.has_value(); });
    }

    bool PointerController::Closed(const PointerSample& sample) const
    {
        return m_trigger == Trigger::Fist ? sample.fist : sample.pinched;
    }

    bool PointerController::SecondPinchStarted(const PointerSample& sample) const
    {
        if (Closed(sample))
        {
            return true;
        }
        const bool pinchTrigger = m_trigger != Trigger::Fist;
        return pinchTrigger && sample.handPresent && sample.pinchRatio < kSecondPinchBelow;
    }

    SteadyTime::duration PointerController::DoubleTapWindow() const
    {
        const std::chrono::duration<float> frames(kDoubleTapWindowFrames * m_frameSeconds);
        return kDoubleTapWindow + std::chrono::duration_cast<SteadyTime::duration>(frames);
    }

    bool PointerController::FistTakesOver(const PointerSample& sample) const
    {
        const bool holding = m_state == State::Holding || m_state == State::Dragging || m_state == State::Scrolling;
        return !holding && m_trigger != Trigger::Fist && sample.fist && Uses(Trigger::Fist);
    }

    bool PointerController::HandOpen(const PointerSample& sample)
    {
        return !sample.fist && !sample.pinched;
    }

    std::chrono::milliseconds PointerController::MaxTapDuration() const
    {
        return m_trigger == Trigger::Fist ? kMaxFistTapDuration : kMaxTapDuration;
    }

    PointerController::State PointerController::AfterRelease() const
    {
        return m_trigger == Trigger::Fist ? State::IgnoringPinch : State::Following;
    }

    PointerCommand PointerController::Start(Trigger trigger, const PointerSample& latest, SteadyTime now)
    {
        m_trigger = trigger;
        if (trigger != Trigger::Fist && latest.nearlyFist && Uses(Trigger::Fist))
        {
            return Ignore(GestureEvent::LooksLikeFist, latest, now);
        }
        if (latest.capturedAt - m_presentSince < kSettleTime)
        {
            return Ignore(GestureEvent::TooSoon, latest, now);
        }
        if (HandSpeed(latest) > kMaxPinchStartSpeed)
        {
            return Ignore(GestureEvent::HandMoving, latest, now);
        }
        m_spot = PositionBefore(latest.capturedAt - kPinchLookBack);
        m_pinchStart = latest.hand;
        BeginPinch(latest);
        Enter(State::FirstPinch, now);
        return { m_spot };
    }

    std::optional<PointerAction> PointerController::ActionFor(Gesture gesture) const
    {
        return m_gestures[SlotOf(m_trigger)][static_cast<std::size_t>(gesture)];
    }

    PointerCommand PointerController::Perform(Gesture gesture, SteadyTime now)
    {
        Enter(AfterRelease(), now);
        const auto action = ActionFor(gesture);
        return action ? Click(*action) : PointerCommand{ .event = GestureEvent::NoAction };
    }

    PointerCommand PointerController::StartHold(bool moved, const PointerSample& latest, SteadyTime now)
    {
        // A still pinch may yet end in a right click, so the button waits to see whether the hand moves.
        if (!moved && ActionFor(Gesture::Hold))
        {
            Enter(State::LongPress, now);
            return { m_spot };
        }
        return PressButton(moved, latest, now);
    }

    PointerCommand PointerController::PressButton(bool moved, const PointerSample& latest, SteadyTime now)
    {
        if (ActionFor(Gesture::HoldAndMove) != PointerAction::PressAndHold)
        {
            return Ignore(moved ? GestureEvent::HandMoving : GestureEvent::NoAction, latest, now);
        }
        Enter(moved ? State::Dragging : State::Holding, now);
        return { m_spot, ButtonAction::LeftDown, GestureEvent::Hold };
    }

    PointerCommand PointerController::WhileLongPressed(const PointerSample& latest, SteadyTime now)
    {
        if (!latest.handPresent)
        {
            return Cancel(now);
        }
        if (!StillClosed(latest))
        {
            return Perform(Gesture::Hold, now);
        }
        if (MovedAway(latest))
        {
            return PressButton(true, latest, now);
        }
        return { m_spot };
    }

    PointerCommand PointerController::Click(PointerAction action) const
    {
        switch (action)
        {
        case PointerAction::LeftClick:
            return { m_spot, ButtonAction::LeftClick, GestureEvent::LeftClick };
        case PointerAction::RightClick:
            return { m_spot, ButtonAction::RightClick, GestureEvent::RightClick };
        case PointerAction::DoubleClick:
            return { m_spot, ButtonAction::DoubleClick, GestureEvent::DoubleClick };
        case PointerAction::MinimizeWindow:
            return { .event = GestureEvent::MinimizeWindow, .system = SystemAction::MinimizeWindow };
        case PointerAction::PressAndHold:
        case PointerAction::Scroll:
            break;
        }
        return { .event = GestureEvent::NoAction };
    }

    PointerCommand PointerController::WhileHeld(const PointerSample& latest, SteadyTime now)
    {
        if (HandGone(latest, now))
        {
            Enter(State::Following, now);
            return { .button = ButtonAction::LeftUp, .event = GestureEvent::LetGoHandLost };
        }
        if (!latest.handPresent)
        {
            return {};
        }
        if (m_state == State::Holding && MovedAway(latest))
        {
            Enter(State::Dragging, now);
        }
        const Point2 at = m_state == State::Dragging ? Glide(Predict(latest, now), latest, now) : m_spot;
        if (!StillPinched())
        {
            Enter(AfterRelease(), now);
            return { at, ButtonAction::LeftUp, GestureEvent::LetGo };
        }
        return { at };
    }

    PointerCommand PointerController::StartScroll(SteadyTime now)
    {
        Enter(State::Scrolling, now);
        m_wheelSent = 0;
        m_wheelGoal = 0.0f;
        m_wheelGlideFrom = 0.0f;
        m_wheelSample = {};
        return { .moveTo = m_spot, .event = GestureEvent::Scroll };
    }

    PointerCommand PointerController::WhileScrolling(const PointerSample& latest, SteadyTime now)
    {
        if (HandGone(latest, now))
        {
            Enter(State::Following, now);
            return { .event = GestureEvent::LetGoHandLost };
        }
        if (!latest.handPresent)
        {
            return { .moveTo = m_spot };
        }
        if (!StillPinched())
        {
            Enter(State::AfterScroll, now);
            return { .moveTo = m_spot, .event = GestureEvent::LetGo };
        }
        return ScrollSmoothly(latest.hand.y, latest, now);
    }

    // Measured from where the pinch began, so the distance it took to tell a scroll from a tap scrolls too.
    PointerCommand PointerController::ScrollSmoothly(float handHeight, const PointerSample& latest, SteadyTime now)
    {
        if (latest.capturedAt != m_wheelSample)
        {
            m_wheelSample = latest.capturedAt;
            const float wanted = (handHeight - m_pinchStart.y) * kNotchesPerScreen * kWheelNotch;
            const float slack = kScrollSlack * kWheelNotch;
            m_wheelGoal = std::clamp(m_wheelGoal, wanted - slack, wanted + slack);
            m_wheelGlideFrom = static_cast<float>(m_wheelSent);
            m_wheelGlideStart = now;
        }
        const float elapsed = std::chrono::duration<float>(now - m_wheelGlideStart).count();
        const float progress = std::clamp(elapsed / (kGlideFrames * m_frameSeconds), 0.0f, 1.0f);
        const int position = static_cast<int>(std::lround(m_wheelGlideFrom + (m_wheelGoal - m_wheelGlideFrom) * progress));
        const int step = position - m_wheelSent;
        m_wheelSent = position;
        return { .moveTo = m_spot, .wheelDelta = step };
    }

    // The hand moved while the pointer stayed put, so following it now would jump; PointerGestures moves the
    // active area to put the hand on the pointer, and samples taken before that are skipped.
    PointerCommand PointerController::WaitForArea(const PointerSample& latest, SteadyTime now)
    {
        const bool areaMoved = std::hypot(latest.position.x - m_spot.x, latest.position.y - m_spot.y) * latest.activeAreaSize <= kDragDistance;
        if (!latest.handPresent || areaMoved || now - m_stateSince > kAreaMoveWait)
        {
            Enter(State::IgnoringPinch, now);
            return Follow(latest, now);
        }
        return { .moveTo = m_spot };
    }

    bool PointerController::CursorFollowsHand() const
    {
        return m_state == State::Following || m_state == State::IgnoringPinch || m_state == State::Dragging;
    }

    bool PointerController::StillClosed(const PointerSample& sample) const
    {
        return m_trigger == Trigger::Fist ? sample.fist : StillPinched();
    }

    void PointerController::BeginPinch(const PointerSample& latest)
    {
        m_pinchValue = latest.pinchRatio;
        m_grip = m_pinchValue;
        m_framesOpen = 0;
        m_partlyOpenSince.reset();
        m_pinchSampleAt = latest.capturedAt;
    }

    void PointerController::TrackPinch(const PointerSample& sample)
    {
        if (!sample.handPresent || sample.capturedAt <= m_pinchSampleAt)
        {
            return;
        }
        const float seconds = std::chrono::duration<float>(sample.capturedAt - m_pinchSampleAt).count();
        m_pinchSampleAt = sample.capturedAt;
        m_pinchValue += (sample.pinchRatio - m_pinchValue) * Blend(seconds, kPinchSmoothing);
        m_framesOpen = m_pinchValue >= PinchDetector::kReleaseAbove ? m_framesOpen + 1 : 0;
        if (m_pinchValue >= m_grip + kPartlyOpenRise)
        {
            if (!m_partlyOpenSince)
            {
                m_partlyOpenSince = sample.capturedAt;
            }
            return;
        }
        m_partlyOpenSince.reset();
        // A tighter grip counts at once, so a young pinch is measured from how tight it got, not from where it
        // crossed kPressBelow; a looser one only over kGripFollowing, so fingers relaxing slowly keep a hold.
        m_grip = m_pinchValue < m_grip ? m_pinchValue : m_grip + (m_pinchValue - m_grip) * Blend(seconds, kGripFollowing);
    }

    bool PointerController::StillPinched() const
    {
        const bool fullyOpen = m_framesOpen >= PinchDetector::kFramesToRelease;
        const bool partlyOpen = m_partlyOpenSince && m_pinchSampleAt - *m_partlyOpenSince >= kPartlyOpenFor;
        return !fullyOpen && !partlyOpen;
    }

    bool PointerController::HandGone(const PointerSample& latest, SteadyTime now)
    {
        if (latest.handPresent)
        {
            m_handMissingSince.reset();
            return false;
        }
        if (!m_handMissingSince)
        {
            m_handMissingSince = now;
        }
        return now - *m_handMissingSince > kLostHandGrace;
    }

    // Lets the cursor follow the hand again; this pinch can no longer click.
    PointerCommand PointerController::Ignore(GestureEvent reason, const PointerSample& latest, SteadyTime now)
    {
        Enter(State::IgnoringPinch, now);
        auto command = Follow(latest, now);
        command.event = reason;
        return command;
    }

    PointerCommand PointerController::Cancel(SteadyTime now)
    {
        Enter(State::Following, now);
        return { .event = GestureEvent::HandLost };
    }

    bool PointerController::MovedAway(const PointerSample& latest) const
    {
        return std::hypot(latest.hand.x - m_pinchStart.x, latest.hand.y - m_pinchStart.y) * latest.activeAreaSize > kDragDistance;
    }

    void PointerController::Remember(const PointerSample& sample)
    {
        if (sample.handPresent && (m_history.empty() || !m_history.back().handPresent))
        {
            m_presentSince = sample.capturedAt;
        }
        NoteFrameInterval(sample);
        m_history.push_back(sample);
        while (m_history.front().capturedAt < sample.capturedAt - kHistoryLength)
        {
            m_history.pop_front();
        }
    }

    void PointerController::NoteFrameInterval(const PointerSample& sample)
    {
        if (m_history.empty() || !sample.handPresent || !m_history.back().handPresent)
        {
            return;
        }
        const float seconds = std::chrono::duration<float>(sample.capturedAt - m_history.back().capturedAt).count();
        if (seconds > 0.0f)
        {
            m_frameSeconds += (std::clamp(seconds, kShortestFrame, kLongestFrame) - m_frameSeconds) * kFrameAveraging;
        }
    }

    void PointerController::Enter(State state, SteadyTime now)
    {
        m_handMissingSince.reset();
        m_state = state;
        m_stateSince = now;
    }

    // The newest position from before `time`, never looking past a moment the hand was gone.
    Point2 PointerController::PositionBefore(SteadyTime time) const
    {
        Point2 position = m_history.back().position;
        for (const auto& sample : m_history | std::views::reverse)
        {
            if (!sample.handPresent)
            {
                break;
            }
            position = sample.position;
            if (sample.capturedAt <= time)
            {
                break;
            }
        }
        return position;
    }
}
