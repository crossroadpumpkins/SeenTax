#pragma once

#include <optional>

namespace seentax
{
    struct HandModels;

    struct LiveOptions
    {
        bool moveCursor = true;
        std::optional<int> secondsToRun;
        std::optional<int> failCameraAfterSeconds;
        std::optional<int> failGpuAfterSeconds;
    };

    int RunLiveTracking(const LiveOptions& options, HandModels& models);
}
