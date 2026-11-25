#pragma once

#include <chrono>
#include <optional>
#include <string>
#include <string_view>

#include "CursorMapping.h"
#include "GesturePipeline.h"
#include "HandPointer.h"
#include "Kernel/CommandExecutor.h"
#include "PointerController.h"
#include "PointerDriver.h"
#include "Settings.h"
#include "Timing.h"

namespace seentax
{
    // SeenTax's gestures: the index fingertip moves the pointer (HandPointer), and pinches, the fist and the
    // two-hand frame become clicks, holds, scrolling, closing a window and screenshots (PointerController,
    // run by PointerDriver at the display's refresh rate).
    class PointerGestures final : public GesturePipeline
    {
    public:
        // The second hand is looked for while the followed hand makes an L and this long after.
        static constexpr std::chrono::milliseconds kOtherHandGrace{ 300 };

        // The executor must outlive the pipeline.
        explicit PointerGestures(CommandExecutor& executor);

        int RefreshRateHz() const { return m_driver.RefreshRateHz(); }

        bool WantsOtherHand(const TrackedFrame& tracked, Clock::time_point at) override;
        void Track(const HandFrame& frame) override;
        void Pause(Clock::time_point at) override;
        void LetGo(Clock::time_point at) override;
        Point2 PointedSpot(const CameraFrame& frame, const TrackedFrame& tracked) const override;
        void FillPreview(PreviewHeader& header) const override;
        std::string DescribeHand(const TrackedFrame& last) const override;
        std::string TakeReport(double seconds) override;

    private:
        struct TimedEvent
        {
            GestureEvent event = GestureEvent::None;
            Clock::time_point at;
        };

        void UsePoses(const PoseBindings& poses);
        Point2 PointerCenter(const HandFrame& frame, bool backInRange);
        void KeepPointerInPlace(const HandFrame& frame, std::string_view why);

        CommandExecutor& m_executor;
        HandPointer m_pointer;
        std::optional<PoseBindings> m_poses;
        bool m_fistUsed = false;
        ActiveArea m_area = kDefaultActiveArea;
        std::optional<Point2> m_handCenter;
        Point2 m_handCenterFrom;
        bool m_wrongDistance = false;
        std::optional<Clock::time_point> m_madeLAt;
        TimedEvent m_lastEvent;
        PointerDriver m_driver; // last: its thread starts in the constructor
    };
}
