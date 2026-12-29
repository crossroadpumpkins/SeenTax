#include "SystemActions.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string_view>

#include <winrt/base.h>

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

        // 0 if Windows doesn't say.
        DWORD IntegrityLevel(HANDLE token)
        {
            alignas(TOKEN_MANDATORY_LABEL) std::array<std::byte, sizeof(TOKEN_MANDATORY_LABEL) + SECURITY_MAX_SID_SIZE> buffer{};
            DWORD size = 0;
            if (!GetTokenInformation(token, TokenIntegrityLevel, buffer.data(), static_cast<DWORD>(buffer.size()), &size))
            {
                return 0;
            }
            const PSID level = reinterpret_cast<const TOKEN_MANDATORY_LABEL*>(buffer.data())->Label.Sid;
            return *GetSidSubAuthority(level, *GetSidSubAuthorityCount(level) - 1);
        }

        bool RunsAsAdministrator(DWORD processId)
        {
            const winrt::handle process{ OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, processId) };
            winrt::handle token;
            if (!process || !OpenProcessToken(process.get(), TOKEN_QUERY, token.put()))
            {
                return GetLastError() == ERROR_ACCESS_DENIED; // Windows hides an administrator's process from others
            }
            const DWORD level = IntegrityLevel(token.get());
            return level >= SECURITY_MANDATORY_HIGH_RID && level > IntegrityLevel(GetCurrentProcessToken());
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

    std::optional<std::uint32_t> FocusedAdminProcess()
    {
        DWORD process = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &process);
        return process != 0 && RunsAsAdministrator(process) ? std::optional<std::uint32_t>(process) : std::nullopt;
    }
}
