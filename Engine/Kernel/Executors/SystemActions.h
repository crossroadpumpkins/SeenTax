#pragma once

namespace seentax
{
    enum class MinimizeResult
    {
        Sent,
        NoWindow,
        ShellWindow,
        OwnWindow,
        Refused,
    };

    // SC_MINIMIZE via WM_SYSCOMMAND, so apps that minimize their own way still do.
    MinimizeResult MinimizeFocusedWindow();

}
