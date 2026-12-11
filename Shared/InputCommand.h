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
        Screenshot,
    };

    // What the kernel's CommandExecutor does with the real mouse and Windows, in this order: move, button,
    // wheel, system action. Positions are fractions 0..1 of the desktop. A gesture pipeline decides these;
    // the executor never knows which gesture asked for them.
    struct InputCommand
    {
        std::optional<Point2> moveTo;
        ButtonAction button = ButtonAction::None;
        int wheelNotches = 0;
        SystemAction system = SystemAction::None;
    };
}
