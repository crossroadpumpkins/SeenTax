#include "TrackingStatus.h"

#include <format>

#include "Gestures/GesturePipeline.h"
#include "HandRegion.h"
#include "Kernel/HandLandmarkModel.h"
#include "Log.h"
#include "Settings.h"

namespace seentax
{
    namespace
    {
        constexpr double kSlowCameraFps = 20.0;
    }

    std::string HandStatus(const TrackingInterval& interval, const TrackedFrame& last, const GesturePipeline& gestures, bool calibrating, float handSquare)
    {
        if (interval.frames == 0)
        {
            return "no camera frames";
        }
        if (last.handFound)
        {
            const auto gestureValues = gestures.DescribeHand(last);
            return std::format("tracking: {} hand (presence {:.2f}){}, hand square {:.2f} of the picture ({}){}{}", NameOf(HandOf(*last.model), kHandNames),
                               last.model->handPresence, calibrating ? ", recalibrating" : "", handSquare, Describe(DistanceOf(handSquare)),
                               gestureValues.empty() ? "" : ", ", gestureValues);
        }
        if (last.switchingHands)
        {
            return "switching hands";
        }
        if (last.check == HandCheck::Checking || TurnedDown(last.check))
        {
            return std::format("{} (presence {:.2f})", Describe(last.check), last.model->handPresence);
        }
        if (last.model)
        {
            return std::format("lost (presence {:.2f})", last.model->handPresence);
        }
        return interval.brightness < kDarkPicture ? "searching (no palm in view; the picture is very dark)" : "searching (no palm in view)";
    }

    void LogStatus(Clock::time_point started, const TrackingInterval& interval, int droppedFrames, const std::string& hand,
                   const std::string& gestureReport)
    {
        const auto now = Clock::now();
        const double seconds = MillisecondsBetween(interval.start, now) / 1000.0;
        const double fps = interval.frames / seconds;
        const double msPerFrame = interval.frames > 0 ? interval.processingMs / interval.frames : 0.0;
        const double latencyMs = interval.frames > 0 ? interval.latencyMs / interval.frames : 0.0;
        const bool cameraIsBottleneck = interval.frames > 0 && fps < kSlowCameraFps && droppedFrames == 0;
        const std::string turnedDown = interval.handsTurnedDown > 0 ? std::format(", {} hand checks failed (most sure {:.2f})", interval.handsTurnedDown,
                                                                                  interval.mostSureTurnedDown)
                                                                    : std::string();
        Log("[{:4.0f} s] {:4.1f} fps{}, {:4.1f} ms per frame, latency {:3.0f} ms, palm detector ran {}x{}, {} dropped, light {:3.0f}%\n"
            "         hand: {} | {}",
            MillisecondsBetween(started, now) / 1000.0, fps, cameraIsBottleneck ? " (camera is slow: more light usually helps)" : "", msPerFrame,
            latencyMs, interval.palmDetectorRuns, turnedDown, droppedFrames, interval.brightness * 100.0f, hand, gestureReport);
    }
}
