#pragma once

#include <optional>

#include "ImagePreprocessing.h"

namespace seentax
{
    enum class ButtonAction
    {
        None,
        LeftClick,
        RightClick,
        DoubleClick,
        LeftDown,
        LeftUp,
    };

    enum class SystemAction
    {
        None,
        MinimizeWindow,
    };

    inline constexpr int kWheelNotch = 120; // WHEEL_DELTA

    // A gesture pipeline decides these; the executor never knows which gesture asked.
    struct InputCommand
    {
        std::optional<Point2> moveTo;
        ButtonAction button = ButtonAction::None;
        int wheelDelta = 0; // kWheelNotch per notch, negative scrolls down; less than a notch scrolls smoothly
        SystemAction system = SystemAction::None;
    };
}
