#pragma once

#include <optional>

#include "ServerPipe.h"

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

    struct EnginePipes
    {
        ServerPipe control;
        ServerPipe preview;
    };

    // Throws if another Engine is running.
    EnginePipes ClaimPipes();

    int RunLiveTracking(const LiveOptions& options, HandModels& models, EnginePipes pipes);
}
