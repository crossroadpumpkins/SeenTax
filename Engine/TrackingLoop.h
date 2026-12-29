#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <stop_token>
#include <string>

#include "ControlMessages.h"
#include "Kernel/Camera.h"
#include "LatestValue.h"
#include "Timing.h"

namespace seentax
{
    class ControlServer;
    class GesturePipeline;
    struct HandModels;
    class HandTracker;
    class PreviewServer;
    class HandOnlyMode;
    class ScreenHints;
    class SettingsStore;

    struct SharedState
    {
        LatestValue<CameraFrame> frames;
        std::atomic<int> droppedFrames{ 0 };
        std::atomic<float> fps{ 0.0f };
        std::atomic<bool> calibrationRequested{ false };
        std::atomic<int> calibrationSecondsLeft{ 0 };
        std::atomic<CalibrationStatus> calibration{ CalibrationStatus::None };
        std::atomic<std::shared_ptr<const std::string>> inferenceText{ std::make_shared<const std::string>() };
        std::atomic<bool> shortcutTaken{ false }; // set by the message loop, read for EngineState
    };

    struct TrackingParts
    {
        SharedState& shared;
        SettingsStore& settings;
        HandModels& models;
        HandTracker& tracker;
        GesturePipeline& gestures;
        ScreenHints& hints;
        HandOnlyMode& handOnlyMode;
        PreviewServer& preview;
        ControlServer& controlPanel;
        bool dryRun = false;
        FailureWindow simulatedGpuFailure;
        std::function<void()> onAdminApp; // runs on the tracking thread
    };

    void RunTrackingLoop(std::stop_token stop, const TrackingParts& parts);
}
