#include "SystemActions.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

#include <winrt/Windows.Storage.h>

#include "Log.h"
#include "WindowsHeaders.h"

#include <shellapi.h> // after windows.h, which WIN32_LEAN_AND_MEAN keeps from including it

namespace seentax
{
    namespace
    {
        constexpr std::array<std::wstring_view, 4> kShellWindowClasses{ L"Progman", L"WorkerW", L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd" };

        // Explorer's counter for Win+PrtScn file names: the N of the next "Screenshot (N).png".
        constexpr wchar_t kExplorerKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer";
        constexpr wchar_t kScreenshotCounter[] = L"ScreenshotIndex";

        INPUT KeyEvent(WORD key, bool release)
        {
            INPUT input{};
            input.type = INPUT_KEYBOARD;
            input.ki.wVk = key;
            input.ki.dwFlags = KEYEVENTF_EXTENDEDKEY | (release ? KEYEVENTF_KEYUP : 0);
            return input;
        }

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

        std::optional<std::filesystem::path> ScreenshotsFolder()
        {
            try
            {
                const winrt::hstring folder = winrt::Windows::Storage::UserDataPaths::GetDefault().Screenshots();
                return std::filesystem::path(std::wstring_view(folder));
            }
            catch (const winrt::hresult_error& error)
            {
                Log("         screenshot: no Screenshots folder: {}", WindowsErrorText(error));
                return std::nullopt;
            }
        }

        // The N of a Win+PrtScn file, "Screenshot (12).png" -> 12. Only the " (N).png" ending is read, because
        // Windows translates the "Screenshot" part.
        std::optional<DWORD> ScreenshotNumber(std::wstring_view name)
        {
            constexpr std::wstring_view kOpen = L" (";
            constexpr std::wstring_view kClose = L").png";
            if (!name.ends_with(kClose))
            {
                return std::nullopt;
            }
            name.remove_suffix(kClose.size());
            const auto open = name.rfind(kOpen);
            if (open == std::wstring_view::npos)
            {
                return std::nullopt;
            }
            const auto digits = name.substr(open + kOpen.size());
            const auto isDigit = [](wchar_t c) { return c >= L'0' && c <= L'9'; };
            if (digits.empty() || digits.size() > 9 || !std::ranges::all_of(digits, isDigit))
            {
                return std::nullopt;
            }
            DWORD number = 0;
            for (const wchar_t digit : digits)
            {
                number = number * 10 + static_cast<DWORD>(digit - L'0');
            }
            return number;
        }

        // Nothing if the folder couldn't be read to the end: a number missed there could be one that's still taken.
        std::optional<DWORD> HighestScreenshotNumber(const std::filesystem::path& folder)
        {
            std::error_code error;
            std::filesystem::directory_iterator file(folder, error);
            if (error == std::errc::no_such_file_or_directory)
            {
                return 0; // Windows makes the folder for the first screenshot
            }
            DWORD highest = 0;
            for (const std::filesystem::directory_iterator end{}; !error && file != end; file.increment(error))
            {
                if (const auto number = ScreenshotNumber(file->path().filename().native()))
                {
                    highest = std::max(highest, *number);
                }
            }
            return error ? std::nullopt : std::optional(highest);
        }

        // Windows numbers Win+PrtScn files from a counter it keeps in the registry and never lowers, so deleting
        // screenshots doesn't bring the numbers back down: in an emptied folder the next one was "Screenshot (85)".
        // Setting the counter to one past the highest number left in the folder starts an empty one at (1) again
        // and never reuses a name that's still there. The counter is Explorer's, not a documented setting; the
        // package manifest lets the packaged Engine change the real one instead of a private copy.
        void NumberAfterLastScreenshot()
        {
            const auto folder = ScreenshotsFolder();
            if (!folder)
            {
                return; // Windows numbers it as before
            }
            const auto highest = HighestScreenshotNumber(*folder);
            if (!highest)
            {
                Log("         screenshot: couldn't read the Screenshots folder, so Windows numbers this one");
                return;
            }
            const DWORD next = *highest + 1;
            DWORD counter = 0;
            DWORD size = sizeof(counter);
            const bool hasCounter =
                RegGetValueW(HKEY_CURRENT_USER, kExplorerKey, kScreenshotCounter, RRF_RT_REG_DWORD, nullptr, &counter, &size) == ERROR_SUCCESS;
            if (hasCounter && counter == next)
            {
                return;
            }
            if (RegSetKeyValueW(HKEY_CURRENT_USER, kExplorerKey, kScreenshotCounter, REG_DWORD, &next, static_cast<DWORD>(sizeof(next))) != ERROR_SUCCESS)
            {
                Log("         screenshot: couldn't change Windows' screenshot counter, so it numbers this one");
                return;
            }
            Log("         screenshot: number {} (Windows' counter was at {})", next, hasCounter ? std::to_string(counter) : std::string("nothing"));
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

    bool TakeScreenshot()
    {
        NumberAfterLastScreenshot();
        std::array inputs{ KeyEvent(VK_LWIN, false), KeyEvent(VK_SNAPSHOT, false), KeyEvent(VK_SNAPSHOT, true), KeyEvent(VK_LWIN, true) };
        return SendInput(static_cast<UINT>(inputs.size()), inputs.data(), sizeof(INPUT)) == inputs.size();
    }

    void OpenScreenshotsFolder()
    {
        const auto folder = ScreenshotsFolder();
        if (!folder)
        {
            return;
        }
        // ShellExecute rather than Launcher::LaunchFolderPathAsync, which works only on a UI thread; the Engine's
        // threads are in the multithreaded apartment.
        const auto result = reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", folder->c_str(), nullptr, nullptr, SW_SHOWNORMAL));
        if (result <= 32)
        {
            Log("Couldn't open the Screenshots folder (ShellExecute error {})", result);
        }
    }
}
