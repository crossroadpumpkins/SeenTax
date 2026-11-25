#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "HandRegion.h"
#include "Kernel/Camera.h"
#include "Kernel/HandTracker.h"
#include "PreviewMessage.h"

namespace seentax
{
    class GesturePipeline;

    // What the kernel adds to the camera view; the gesture pipeline fills in its own part.
    struct PreviewStatus
    {
        double fps = 0.0;
        CursorMode cursor = CursorMode::On;
        bool tooDark = false;
        int calibrationSecondsLeft = 0;
        HandDistance distance = HandDistance::Unknown;
    };

    std::optional<std::vector<std::uint8_t>> MakePreview(const CameraFrame& frame, const TrackedFrame& tracked, const PreviewStatus& status,
                                                         const GesturePipeline& gestures);
}
