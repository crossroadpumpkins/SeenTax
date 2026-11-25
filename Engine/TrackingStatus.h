#pragma once

#include <string>

#include "Kernel/HandTracker.h"
#include "Timing.h"

namespace seentax
{
    class GesturePipeline;

    inline constexpr float kDarkPicture = 0.15f;

    struct TrackingInterval
    {
        Clock::time_point start = Clock::now();
        int frames = 0;
        int palmDetectorRuns = 0;
        int handsTurnedDown = 0;
        float mostSureTurnedDown = 0.0f;
        double processingMs = 0.0;
        double latencyMs = 0.0;
        float brightness = 0.0f;
    };

    // What the kernel knows about the hand, then the gesture values the pipeline adds.
    std::string HandStatus(const TrackingInterval& interval, const TrackedFrame& last, const GesturePipeline& gestures, bool calibrating, float handSquare);

    // `gestureReport` is the pipeline's TakeReport.
    void LogStatus(Clock::time_point started, const TrackingInterval& interval, int droppedFrames, const std::string& hand,
                   const std::string& gestureReport);
}
