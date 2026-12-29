#pragma once

#include <cstdint>
#include <optional>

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

    // The process id of the app in front if it runs as administrator and the Engine doesn't.
    std::optional<std::uint32_t> FocusedAdminProcess();
}
