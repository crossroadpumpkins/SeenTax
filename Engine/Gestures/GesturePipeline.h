#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "HandRegion.h"
#include "ImagePreprocessing.h"
#include "Kernel/Camera.h"
#include "Kernel/HandTracker.h"
#include "PreviewMessage.h"
#include "Settings.h"
#include "Timing.h"

namespace seentax
{
    enum class HoldReason
    {
        Recalibrating,
        WrongDistance,
    };

    constexpr std::string_view Describe(HoldReason reason)
    {
        switch (reason)
        {
        case HoldReason::Recalibrating:
            return "recalibrating";
        case HoldReason::WrongDistance:
            break;
        }
        return "hand too close or too far";
    }

    // Every hold but a recalibration: when it ends, the pointer continues from the cursor.
    constexpr bool HeldByHand(HoldReason reason)
    {
        return reason != HoldReason::Recalibrating;
    }

    struct HandFrame
    {
        const CameraFrame& camera;
        const TrackedFrame& tracked;
        const Settings& settings;
        HandDistance distance = HandDistance::Unknown;
        std::optional<HoldReason> hold;                // set: the pointer stays where it is and no gesture counts
    };

    // The kernel only sees this interface; any thread may call LetGo, the rest is the tracking thread's.
    class GesturePipeline
    {
    public:
        virtual ~GesturePipeline() = default;

        virtual void Track(const HandFrame& frame) = 0;

        virtual void Pause(Clock::time_point at) = 0;

        virtual void LetGo(Clock::time_point at) = 0;

        // Fractions 0..1 of the camera picture.
        virtual Point2 PointedSpot(const CameraFrame& frame, const TrackedFrame& tracked) const = 0;

        virtual void FillPreview(PreviewHeader& header) const = 0;

        virtual std::string DescribeHand(const TrackedFrame& last) const = 0;
        virtual std::string TakeReport(double seconds) = 0;
    };
}
