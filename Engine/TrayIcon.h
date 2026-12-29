#pragma once

#include <functional>
#include <string>
#include <string_view>

#include "WindowsHeaders.h"

namespace seentax
{
    class TrayIcon
    {
    public:
        // What the menu's items do; all of them run on the thread that made the tray icon.
        struct Actions
        {
            std::function<void()> toggleTracking;
            std::function<void()> openSettings;
            std::function<void()> exit;
        };

        explicit TrayIcon(Actions actions);
        ~TrayIcon();
        TrayIcon(const TrayIcon&) = delete;
        TrayIcon& operator=(const TrayIcon&) = delete;

        void ShowState(bool trackingOn, bool cameraFailed);
        void ShowError(std::wstring_view text);
        void ShowWarning(std::wstring_view text);

    private:
        static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
        LRESULT HandleMessage(UINT message, WPARAM wParam, LPARAM lParam);
        bool RunCommand(UINT command);
        bool AddIcon();
        void Notify(std::wstring_view title, std::wstring_view text, DWORD flags);
        std::wstring Tooltip() const;
        void ShowMenu(POINT at);

        Actions m_actions;
        UINT m_taskbarCreated;
        HWND m_window = nullptr;
        HICON m_icon = nullptr;
        bool m_trackingOn = true;
        bool m_cameraFailed = false;
    };
}
