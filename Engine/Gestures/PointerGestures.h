#pragma once

#include <chrono>
#include <optional>
#include <string>
#include <string_view>

#include "CursorMapping.h"
#include "GesturePipeline.h"
#include "HandPointer.h"
#include "Kernel/Executors/CommandExecutor.h"
#include "Kernel/ScreenHints.h"
#include "PointerController.h"
#include "PointerDriver.h"
#include "Settings.h"
#include "Timing.h"

namespace seentax
{
    class PointerGestures final : public GesturePipeline
    {
    public:
        // The executor and the hints must outlive the pipeline.
        PointerGestures(CommandExecutor& executor, ScreenHints& hints);

        int RefreshRateHz() const { return m_driver.RefreshRateHz(); }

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
        Point2 PointerCenter(const HandFrame& frame, std::string_view continueWhy);
        std::optional<Point2> KeepPointerInPlace(const HandFrame& frame);

        CommandExecutor& m_executor;
        HandPointer m_pointer;
        std::optional<PoseBindings> m_poses;
        bool m_fistUsed = false;
        ActiveArea m_area = kDefaultActiveArea;
        std::optional<Point2> m_handCenter;
        Point2 m_handCenterFrom;
        bool m_handHeld = false;
        bool m_scrolling = false;
        std::string_view m_continueWhy; // set until the area has moved to the cursor
        TimedEvent m_lastEvent;
        PointerDriver m_driver; // last: its thread starts in the constructor
    };
}
