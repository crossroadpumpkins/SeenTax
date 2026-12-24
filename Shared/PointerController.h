#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string_view>

#include "CursorMapping.h"
#include "ImagePreprocessing.h"
#include "InputCommand.h"
#include "Pinch.h"

namespace seentax
{
    using SteadyTime = std::chrono::steady_clock::time_point;

    enum class Trigger : std::uint8_t
    {
        IndexPinch,
        Fist,
    };

    inline constexpr std::size_t kTriggerCount = 2;

    constexpr std::size_t SlotOf(Trigger trigger)
    {
        return static_cast<std::size_t>(trigger);
    }

    struct PointerSample
    {
        SteadyTime capturedAt;
        bool handPresent = false;
        Point2 position;
        Point2 hand; // like position, but not clamped to the screen or slowed down
        Point2 velocity; // desktop widths and heights per second
        bool pinched = false;
        float pinchRatio = 0.0f;
        bool fist = false;
        bool nearlyFist = false;
        float activeAreaSize = kDefaultActiveArea.right - kDefaultActiveArea.left;
    };

    enum class GestureEvent
    {
        None,
        LeftClick,
        RightClick,
        DoubleClick,
        MinimizeWindow,
        Scroll,
        Hold,
        LetGo,
        LetGoHandLost,
        HeldTooLong,
        HandMoving,
        LooksLikeFist,
        TooSoon,
        HandLost,
        NoAction,
    };

    constexpr std::string_view Describe(GestureEvent event)
    {
        switch (event)
        {
        case GestureEvent::LeftClick:
            return "left click";
        case GestureEvent::RightClick:
            return "right click";
        case GestureEvent::DoubleClick:
            return "double click";
        case GestureEvent::MinimizeWindow:
            return "minimize window";
        case GestureEvent::Scroll:
            return "scroll";
        case GestureEvent::Hold:
            return "press and hold";
        case GestureEvent::LetGo:   
            return "let go";
        case GestureEvent::LetGoHandLost:
            return "let go: hand lost";
        case GestureEvent::HeldTooLong:
            return "no click: second tap held too long";
        case GestureEvent::HandMoving:
            return "no click: hand was moving";
        case GestureEvent::LooksLikeFist:
            return "no click: hand looks like a fist";
        case GestureEvent::TooSoon:
            return "no click: hand just appeared";
        case GestureEvent::HandLost:
            return "no click: hand lost";
        case GestureEvent::NoAction:
            return "no action for this pose";
        case GestureEvent::None:
            break;
        }
        return "";
    }

    constexpr bool IsClick(GestureEvent event)
    {
        return event == GestureEvent::LeftClick || event == GestureEvent::RightClick || event == GestureEvent::DoubleClick;
    }

    constexpr std::wstring_view LabelFor(GestureEvent event)
    {
        switch (event)
        {
        case GestureEvent::LeftClick:
            return L"Click";
        case GestureEvent::RightClick:
            return L"Right click";
        case GestureEvent::DoubleClick:
            return L"Double click";
        case GestureEvent::MinimizeWindow:
            return L"Minimize";
        default:
            return {};
        }
    }

    enum class OngoingGesture : std::uint8_t
    {
        None,
        LongPress,
        Holding,
        Dragging,
        Scrolling,
    };

    constexpr std::wstring_view LabelFor(OngoingGesture ongoing)
    {
        switch (ongoing)
        {
        case OngoingGesture::LongPress:
            return L"Right click or drag";
        case OngoingGesture::Holding:
            return L"Holding";
        case OngoingGesture::Dragging:
            return L"Dragging";
        case OngoingGesture::Scrolling:
            return L"Scrolling";
        case OngoingGesture::None:
            break;
        }
        return {};
    }

    enum class Gesture : std::uint8_t
    {
        Tap,
        DoubleTap,
        Hold,
        HoldAndMove,
        Move,
    };

    inline constexpr std::size_t kGestureCount = 5;

    enum class PointerAction : std::uint8_t
    {
        LeftClick,
        RightClick,
        DoubleClick,
        PressAndHold,
        MinimizeWindow,
        Scroll,
    };

    inline constexpr std::size_t kPointerActionCount = 6;

    using TriggerGestures = std::array<std::optional<PointerAction>, kGestureCount>;
    using GestureMap = std::array<TriggerGestures, kTriggerCount>;

    struct PointerCommand
    {
        std::optional<Point2> moveTo;
        ButtonAction button = ButtonAction::None;
        GestureEvent event = GestureEvent::None;
        SystemAction system = SystemAction::None;
        int wheelDelta = 0;

        InputCommand Input() const { return { moveTo, button, wheelDelta, system }; }
    };

    class PointerController
    {
    public:
        static constexpr std::chrono::milliseconds kMaxTapDuration{ 1000 }; // a release can be noticed up to 0.5 s late
        static constexpr std::chrono::milliseconds kDoubleTapWindow{ 700 }; // delays every left click; some recorded double taps took 1.0 s
        static constexpr float kDoubleTapWindowFrames = 2.0f;
        static constexpr float kSecondPinchBelow = 0.42f; // a double tap's second pinch is shallower
        static_assert(kSecondPinchBelow > PinchDetector::kPressBelow && kSecondPinchBelow < PinchDetector::kReleaseAbove);
        static constexpr std::chrono::milliseconds kPinchLookBack{ 100 }; // clicks land where the hand was just before the pinch
        static constexpr std::chrono::milliseconds kSettleTime{ 300 }; // the first frames of a hand are the least reliable
        static constexpr float kMaxPinchStartSpeed = 0.24f; // camera picture widths per second
        static constexpr float kDragDistance = 0.014f; // must stay above how far the knuckles shift in a pinch
        static constexpr std::chrono::milliseconds kSampleTimeout{ 500 };
        static constexpr std::chrono::milliseconds kMaxPrediction{ 40 };
        static constexpr float kPredictionStartSpeed = 0.12f; // slower than this is mostly tracking noise
        static constexpr float kPredictionFullSpeed = 0.57f;
        static constexpr std::chrono::milliseconds kMaxFistTapDuration{ 500 };
        static constexpr float kNotchesPerScreen = 20.0f;
        static constexpr float kScrollSlack = 0.15f;
        static constexpr std::chrono::milliseconds kAreaMoveWait{ 200 };
        static constexpr std::chrono::milliseconds kLostHandGrace{ 350 };
        static constexpr float kPartlyOpenRise = 0.18f;
        static constexpr std::chrono::milliseconds kPartlyOpenFor{ 300 };
        static constexpr std::chrono::milliseconds kPinchSmoothing{ 70 };
        static constexpr std::chrono::milliseconds kGripFollowing{ 1000 };
        static constexpr float kGlideFrames = 1.2f;
        static constexpr std::chrono::milliseconds kMaxGlideGap{ 500 };
        static constexpr float kMovingHandSpeed = 0.075f;

        void SetGestures(const GestureMap& gestures) { m_gestures = gestures; }

        PointerCommand Update(std::optional<PointerSample> sample, SteadyTime now);

        bool Active() const;

        bool FollowsMovingHand() const;

        OngoingGesture Ongoing() const;

    private:
        enum class State
        {
            Following,
            FirstPinch,
            WaitingForSecondPinch,
            SecondPinch,
            LongPress,
            Holding,
            Dragging,
            IgnoringPinch,
            Scrolling,
            AfterScroll,
        };

        PointerCommand Decide(std::optional<PointerSample> sample, SteadyTime now);
        PointerCommand Follow(const PointerSample& latest, SteadyTime now);
        Point2 Glide(Point2 goal, const PointerSample& latest, SteadyTime now);
        std::optional<Trigger> StartingTrigger(const PointerSample& sample) const;
        bool Uses(Trigger trigger) const;
        bool Closed(const PointerSample& sample) const;
        bool SecondPinchStarted(const PointerSample& sample) const;
        SteadyTime::duration DoubleTapWindow() const;
        bool FistTakesOver(const PointerSample& sample) const;
        static bool HandOpen(const PointerSample& sample);
        std::chrono::milliseconds MaxTapDuration() const;
        State AfterRelease() const;
        PointerCommand Start(Trigger trigger, const PointerSample& latest, SteadyTime now);
        std::optional<PointerAction> ActionFor(Gesture gesture) const;
        PointerCommand Perform(Gesture gesture, SteadyTime now);
        PointerCommand StartHold(bool moved, const PointerSample& latest, SteadyTime now);
        PointerCommand PressButton(bool moved, const PointerSample& latest, SteadyTime now);
        PointerCommand WhileLongPressed(const PointerSample& latest, SteadyTime now);
        PointerCommand Click(PointerAction action) const;
        PointerCommand WhileHeld(const PointerSample& latest, SteadyTime now);
        PointerCommand StartScroll(SteadyTime now);
        PointerCommand WhileScrolling(const PointerSample& latest, SteadyTime now);
        PointerCommand ScrollSmoothly(float handHeight, const PointerSample& latest, SteadyTime now);
        PointerCommand WaitForArea(const PointerSample& latest, SteadyTime now);
        bool CursorFollowsHand() 
            const;
        bool StillClosed(const PointerSample& sample) 
            const;
        void BeginPinch(const PointerSample& latest);
        void TrackPinch(const PointerSample& sample);
        bool StillPinched() const;
        bool HandGone(const PointerSample& latest, SteadyTime now);
        PointerCommand Ignore(GestureEvent reason, 
            const PointerSample& latest, SteadyTime now);
        PointerCommand Cancel(SteadyTime now);
        bool MovedAway(const PointerSample& latest) 
            const;
        void Remember(const PointerSample& sample);
        void NoteFrameInterval(const PointerSample& sample);
        void Enter(State state, SteadyTime now);
        Point2 PositionBefore(SteadyTime time) 
            const;

        std::deque<PointerSample> m_history;
        SteadyTime m_presentSince{};
        State m_state = State::Following;
        SteadyTime m_stateSince{};
        GestureMap m_gestures{};
        Trigger m_trigger = Trigger::IndexPinch;
        Point2 m_spot;
        Point2 m_pinchStart;
        float m_pinchValue = 0.0f;
        float m_grip = 0.0f;
        int m_framesOpen = 0;
        std::optional<SteadyTime> m_partlyOpenSince;
        SteadyTime m_pinchSampleAt{};
        int m_wheelSent = 0;
        float m_wheelGoal = 0.0f;
        float m_wheelGlideFrom = 0.0f;
        SteadyTime m_wheelGlideStart{};
        SteadyTime m_wheelSample{};
        std::optional<SteadyTime> m_handMissingSince;
        std::optional<Point2> m_sent;
        SteadyTime m_sentAt{};
        Point2 m_glideFrom;
        SteadyTime m_glideStart{};
        SteadyTime m_glideSample{};
        float m_frameSeconds = 1.0f / 30.0f;
    };
}
