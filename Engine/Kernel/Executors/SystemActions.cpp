#include "SystemActions.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string_view>

#include "WindowsHeaders.h"

namespace seentax
{
    namespace
    {
        constexpr std::array<std::wstring_view, 4> kShellWindowClasses{ L"Progman", L"WorkerW", L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd" };

        bool IsShellWindow(HWND window)
        {
            if (window == GetShellWindow())
            {
                return true;
            }
            std::array<wchar_t, 64> className{};
            const int length = GetClassNameW(window, className.data(), static_cast<int>(className.size()));
            const std::wstring_view name(className.data(), static_cast<std::size_t>(std::max(length, 0)));
            return std::ranges::find(kShellWindowClasses, name) != kShellWindowClasses.end();
        }

        bool IsOwnWindow(HWND window)
        {
            DWORD process = 0;
            GetWindowThreadProcessId(window, &process);
            return process == GetCurrentProcessId();
        }
    }

    MinimizeResult MinimizeFocusedWindow()
    {
        const HWND window = GetForegroundWindow();
        if (!window)
        {
            return MinimizeResult::NoWindow;
        }
        if (IsShellWindow(window))
        {
            return MinimizeResult::ShellWindow;
        }
        if (IsOwnWindow(window))
        {
            return MinimizeResult::OwnWindow;
        }
        return PostMessageW(window, WM_SYSCOMMAND, SC_MINIMIZE, 0) ? MinimizeResult::Sent : MinimizeResult::Refused;
    }
}
