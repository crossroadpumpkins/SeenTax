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
    // Why the kernel keeps the hand from driving input on this frame.
    enum class HoldReason
    {
        Recalibrating,
        WrongDistance, // the distance hint says Move closer or Move back
        PartlyOutside, // HandViewGate: not all 21 points are inside the picture
        PalmTurned,    // HandViewGate: the palm doesn't face the camera
    };

    constexpr std::string_view Describe(HoldReason reason)
    {
        switch (reason)
        {
        case HoldReason::Recalibrating:
            return "recalibrating";
        case HoldReason::WrongDistance:
            return "hand too close or too far";
        case HoldReason::PartlyOutside:
            return "part of the hand outside the picture";
        case HoldReason::PalmTurned:
            break;
        }
        return "palm turned away from the camera";
    }

    // Every hold but a recalibration: when it ends, the pointer continues from the cursor.
    constexpr bool HeldByHand(HoldReason reason)
    {
        return reason != HoldReason::Recalibrating;
    }

    // One camera frame, as the kernel saw it.
    struct HandFrame
    {
        const CameraFrame& camera;
        const TrackedFrame& tracked;
        const Settings& settings;
        HandDistance distance = HandDistance::Unknown; // the distance hint, smoothed
        std::optional<HoldReason> hold;                // set: the pointer stays where it is and no gesture counts
    };

    // Everything between a tracked hand and the real mouse: smoothing, mapping to the screen, gestures, and
    // the InputCommands they turn into. The kernel (camera, models, HandTracker, distance hint,
    // CommandExecutor) never looks past this interface, so the gestures can change without touching it, and
    // another set of gestures is another class implementing it.
    //
    // The Engine's tracking thread calls everything here except LetGo, which any thread may call.
    class GesturePipeline
    {
    public:
        virtual ~GesturePipeline() = default;

        // Asked once a frame, after the tracker found the hand it follows and before it looks for a second
        // one (HandTracker::FindOtherHand), which costs time and runs only when asked.
        virtual bool WantsOtherHand(const TrackedFrame& tracked, Clock::time_point at) = 0;

        // Once per camera frame while hand tracking is on.
        virtual void Track(const HandFrame& frame) = 0;

        // Hand tracking was turned off.
        virtual void Pause(Clock::time_point at) = 0;

        // Lets go of anything held (a button down) at once.
        virtual void LetGo(Clock::time_point at) = 0;

        // Where the hand points, as fractions 0..1 of the camera picture. Recentering averages it.
        virtual Point2 PointedSpot(const CameraFrame& frame, const TrackedFrame& tracked) const = 0;

        // The pipeline's part of the camera view: the pinch bar, the last gesture, the active area.
        virtual void FillPreview(PreviewHeader& header) const = 0;

        // For the status line, once a second: the followed hand's gesture values...
        virtual std::string DescribeHand(const TrackedFrame& last) const = 0;
        // ...and what the pipeline did since the last call.
        virtual std::string TakeReport(double seconds) = 0;
    };
}
