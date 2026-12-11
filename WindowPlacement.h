#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include <windows.h> // GetDpiForSystem; pch.h has it too, this keeps the header complete on its own
#include <winrt/Microsoft.UI.Windowing.h>
#include <winrt/Windows.Graphics.h>

#pragma comment(lib, "user32") // GetDpiForSystem

// Sizing and placing the Control Panel's windows. AppWindow works in physical pixels, XAML in DIPs (1/96 inch).
namespace seentax
{
    inline std::int32_t ToPixels(double dips, double scale)
    {
        return static_cast<std::int32_t>(std::lround(dips * scale));
    }

    // A new window opens at this size in the middle of the screen, but never bigger than the screen. Its content
    // hasn't loaded yet, so there is no XAML scale to read: the system scale is used.
    inline void CenterOnScreen(winrt::Microsoft::UI::Windowing::AppWindow const& window, double widthDips, double heightDips)
    {
        using winrt::Microsoft::UI::Windowing::DisplayArea;
        using winrt::Microsoft::UI::Windowing::DisplayAreaFallback;
        const double scale = GetDpiForSystem() / 96.0;
        const auto workArea = DisplayArea::GetFromWindowId(window.Id(), DisplayAreaFallback::Nearest).WorkArea();
        // (std::min) in parentheses: <windows.h> defines a min macro that would otherwise replace it.
        const std::int32_t width = (std::min)(ToPixels(widthDips, scale), workArea.Width);
        const std::int32_t height = (std::min)(ToPixels(heightDips, scale), workArea.Height);
        window.MoveAndResize({ workArea.X + (workArea.Width - width) / 2, workArea.Y + (workArea.Height - height) / 2, width, height });
    }

    // So the toolbar's button brings back a window even when it was minimized.
    inline void RestoreIfMinimized(winrt::Microsoft::UI::Windowing::AppWindow const& window)
    {
        using winrt::Microsoft::UI::Windowing::OverlappedPresenter;
        using winrt::Microsoft::UI::Windowing::OverlappedPresenterState;
        const auto presenter = window.Presenter().try_as<OverlappedPresenter>();
        if (presenter && presenter.State() == OverlappedPresenterState::Minimized)
        {
            presenter.Restore();
        }
    }
}
