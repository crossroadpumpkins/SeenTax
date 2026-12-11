#include "ScreenHints.h"

#include <algorithm>
#include <cmath>
#include <exception>
#include <stdexcept>
#include <string>
#include <utility>

#include <shellscalingapi.h>

#include "Log.h"

#pragma comment(lib, "shcore")

namespace seentax
{
    namespace
    {
        constexpr wchar_t kHintsClass[] = L"SeenTaxHints";
        constexpr UINT kLabelChangedMessage = WM_APP + 1;
        constexpr UINT kDistanceChangedMessage = WM_APP + 2;
        constexpr UINT_PTR kTickTimerId = 1;

        constexpr auto kFadeTime = std::chrono::milliseconds(150);
        // A hand that's too close or too far is easily lost for a few frames; undimming at once would flicker.
        constexpr auto kNoHandGrace = std::chrono::milliseconds(400);
        constexpr float kDimOpacity = 0.4f;

        // Where a tooltip would be: below and right of the arrow, so it never covers what the pointer is on.
        constexpr float kLabelRight = 16.0f;
        constexpr float kLabelDown = 20.0f;
        constexpr float kLabelFlippedGap = 4.0f; // from the pointer's tip, when the label doesn't fit there

        constexpr TextCard::Style kLabelStyle{ L"Segoe UI Variable Text", 12.0f, DWRITE_FONT_WEIGHT_NORMAL, 8.0f, 4.0f, 4.0f };
        constexpr TextCard::Style kDistanceStyle{ L"Segoe UI Variable Display", 28.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, 32.0f, 16.0f, 8.0f };

        // The same words as the camera view's distance hint.
        std::wstring_view HintFor(HandDistance distance)
        {
            switch (distance)
            {
            case HandDistance::TooClose:
                return L"Move back";
            case HandDistance::TooFar:
                return L"Move closer";
            case HandDistance::Good:
            case HandDistance::Unknown:
                break;
            }
            return {};
        }

        UINT MonitorDpi(HMONITOR monitor)
        {
            UINT dpiX = USER_DEFAULT_SCREEN_DPI;
            UINT dpiY = USER_DEFAULT_SCREEN_DPI;
            return SUCCEEDED(GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dpiX, &dpiY)) ? dpiX : USER_DEFAULT_SCREEN_DPI;
        }

        LONG ToPixels(float dips, UINT dpi)
        {
            return std::lround(dips * static_cast<float>(dpi) / static_cast<float>(USER_DEFAULT_SCREEN_DPI));
        }

        BYTE ToByte(float opacity)
        {
            return static_cast<BYTE>(std::lround(std::clamp(opacity, 0.0f, 1.0f) * 255.0f));
        }

        MONITORINFO InfoOf(HMONITOR monitor)
        {
            MONITORINFO info{};
            info.cbSize = sizeof(info);
            GetMonitorInfoW(monitor, &info);
            return info;
        }

        // Where the user is looking.
        HMONITOR CursorMonitor()
        {
            POINT cursor{};
            GetCursorPos(&cursor);
            return MonitorFromPoint(cursor, MONITOR_DEFAULTTOPRIMARY);
        }
    }

    float ScreenHints::Fade::At(Clock::time_point now) const
    {
        const float progress = std::chrono::duration<float>(now - start) / kFadeTime;
        return from + (to - from) * std::clamp(progress, 0.0f, 1.0f);
    }

    bool ScreenHints::Fade::Finished(Clock::time_point now) const
    {
        return now - start >= kFadeTime;
    }

    void ScreenHints::Fade::Toward(float target, Clock::time_point now)
    {
        if (target != to)
        {
            from = At(now);
            to = target;
            start = now;
        }
    }

    ScreenHints::ScreenHints()
        : m_label(kLabelStyle, nullptr), m_dim(CreateOverlayWindow(nullptr, true)), m_distanceCard(kDistanceStyle, m_dim.get())
    {
        const HINSTANCE instance = GetModuleHandleW(nullptr);
        WNDCLASSEXW windowClass{};
        windowClass.cbSize = sizeof(windowClass);
        windowClass.lpfnWndProc = WindowProc;
        windowClass.hInstance = instance;
        windowClass.lpszClassName = kHintsClass;
        if (!RegisterClassExW(&windowClass) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        {
            throw std::runtime_error("Couldn't register the screen hints' window class");
        }
        m_window.reset(CreateWindowExW(0, kHintsClass, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, instance, this));
        if (!m_window)
        {
            throw std::runtime_error("Couldn't create the screen hints' message window");
        }
    }

    ScreenHints::~ScreenHints()
    {
        KillTimer(m_window.get(), kTickTimerId);
        SetWindowLongPtrW(m_window.get(), GWLP_USERDATA, 0); // a message still queued finds no one to handle it
    }

    void ScreenHints::ShowLabel(std::wstring_view text, std::optional<std::chrono::milliseconds> duration)
    {
        {
            const std::scoped_lock lock(m_mutex);
            m_labelRequest.text = text;
            m_labelRequest.until = duration ? std::optional(Clock::now() + *duration) : std::nullopt;
            ++m_labelRequest.number;
        }
        PostMessageW(m_window.get(), kLabelChangedMessage, 0, 0);
    }

    void ScreenHints::HideLabel()
    {
        ShowLabel({}, std::nullopt);
    }

    void ScreenHints::ShowDistance(HandDistance distance)
    {
        {
            const std::scoped_lock lock(m_mutex);
            if (m_distanceRequest == distance)
            {
                return;
            }
            m_distanceRequest = distance;
        }
        PostMessageW(m_window.get(), kDistanceChangedMessage, 0, 0);
    }

    LRESULT CALLBACK ScreenHints::WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
    {
        if (message == WM_NCCREATE)
        {
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<const CREATESTRUCTW*>(lParam)->lpCreateParams));
        }
        auto* self = reinterpret_cast<ScreenHints*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        const bool ours = message == kLabelChangedMessage || message == kDistanceChangedMessage || (message == WM_TIMER && wParam == kTickTimerId);
        if (self && ours)
        {
            self->Handle(message);
            return 0;
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    // An exception mustn't go up into Windows' message dispatch: a hint that can't be drawn is logged and left out.
    void ScreenHints::Handle(UINT message) noexcept
    {
        std::string failure;
        try
        {
            switch (message)
            {
            case kLabelChangedMessage:
                TakeLabelRequest();
                break;
            case kDistanceChangedMessage:
                TakeDistanceRequest();
                break;
            default:
                Tick();
                break;
            }
        }
        catch (const winrt::hresult_error& error)
        {
            failure = WindowsErrorText(error);
        }
        catch (const std::exception& error)
        {
            failure = error.what();
        }
        if (!failure.empty() && !std::exchange(m_loggedFailure, true))
        {
            Log("Couldn't show a hint on the screen: {}", failure);
        }
    }

    void ScreenHints::TakeLabelRequest()
    {
        LabelRequest request;
        {
            const std::scoped_lock lock(m_mutex);
            request = m_labelRequest;
        }
        if (request.number == m_labelNumber)
        {
            return;
        }
        m_labelNumber = request.number;
        const auto now = Clock::now();
        if (request.text.empty())
        {
            m_labelUntil.reset();
            m_labelFade.Toward(0.0f, now);
            KeepTicking(true);
            return;
        }
        m_labelText = std::move(request.text);
        m_labelUntil = request.until;
        m_labelColors = CurrentCardColors();
        m_labelFade = { 1.0f, 1.0f, now }; // at once, without fading in: it answers a gesture
        PlaceLabel(now);
        KeepTicking(true);
    }

    void ScreenHints::TakeDistanceRequest()
    {
        HandDistance distance = HandDistance::Unknown;
        {
            const std::scoped_lock lock(m_mutex);
            distance = m_distanceRequest;
        }
        const auto now = Clock::now();
        if (const auto hint = HintFor(distance); !hint.empty())
        {
            m_undimAt.reset();
            Dim(hint, now);
            return;
        }
        if (!m_dimShown)
        {
            return;
        }
        if (distance == HandDistance::Unknown)
        {
            if (!m_undimAt)
            {
                m_undimAt = now + kNoHandGrace;
            }
        }
        else
        {
            m_undimAt.reset();
            m_dimFade.Toward(0.0f, now);
        }
        KeepTicking(true);
    }

    void ScreenHints::Tick()
    {
        const auto now = Clock::now();
        if (m_label.Shown())
        {
            if (m_labelUntil && now >= *m_labelUntil)
            {
                m_labelUntil.reset();
                m_labelFade.Toward(0.0f, now);
            }
            if (m_labelFade.to == 0.0f && m_labelFade.Finished(now))
            {
                m_label.Hide();
            }
            else
            {
                PlaceLabel(now);
            }
        }
        if (m_dimShown)
        {
            if (m_undimAt && now >= *m_undimAt)
            {
                m_undimAt.reset();
                m_dimFade.Toward(0.0f, now);
            }
            if (m_dimFade.to == 0.0f && m_dimFade.Finished(now))
            {
                Undim();
            }
            else
            {
                ShowDimAt(m_dimFade.At(now));
            }
        }
        KeepTicking(m_label.Shown() || m_dimShown);
    }

    // Follows the real cursor, however it moves: by the hand, by the mouse, or not at all while a scroll holds it.
    void ScreenHints::PlaceLabel(Clock::time_point now)
    {
        POINT cursor{};
        if (!GetCursorPos(&cursor))
        {
            return; // while the secure desktop (a UAC prompt) is up, for one
        }
        const HMONITOR monitor = MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST);
        const UINT dpi = MonitorDpi(monitor);
        const SIZE size = m_label.Draw(m_labelText, dpi, m_labelColors);
        const RECT screen = InfoOf(monitor).rcMonitor;
        POINT at{ cursor.x + ToPixels(kLabelRight, dpi), cursor.y + ToPixels(kLabelDown, dpi) };
        if (at.x + size.cx > screen.right)
        {
            at.x = cursor.x - ToPixels(kLabelFlippedGap, dpi) - size.cx;
        }
        if (at.y + size.cy > screen.bottom)
        {
            at.y = cursor.y - ToPixels(kLabelFlippedGap, dpi) - size.cy;
        }
        m_label.Show(at, ToByte(m_labelFade.At(now)));
    }

    void ScreenHints::Dim(std::wstring_view text, Clock::time_point now)
    {
        const HMONITOR monitor = CursorMonitor();
        const UINT dpi = MonitorDpi(monitor);
        const SIZE size = m_distanceCard.Draw(text, dpi, CurrentCardColors());
        const RECT work = InfoOf(monitor).rcWork;
        m_distanceCardAt = { work.left + (work.right - work.left - size.cx) / 2, work.top + (work.bottom - work.top - size.cy) / 2 };
        if (!m_dimShown)
        {
            // Every monitor; measured each time, since monitors come and go.
            m_dimAlpha = 0;
            SetLayeredWindowAttributes(m_dim.get(), 0, m_dimAlpha, LWA_ALPHA);
            SetWindowPos(m_dim.get(), HWND_TOPMOST, GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN),
                         GetSystemMetrics(SM_CXVIRTUALSCREEN), GetSystemMetrics(SM_CYVIRTUALSCREEN), SWP_NOACTIVATE | SWP_SHOWWINDOW);
            m_dimShown = true;
        }
        m_dimFade.Toward(1.0f, now);
        ShowDimAt(m_dimFade.At(now));
        KeepTicking(true);
    }

    void ScreenHints::ShowDimAt(float opacity)
    {
        const BYTE alpha = ToByte(opacity * kDimOpacity);
        if (alpha != m_dimAlpha)
        {
            SetLayeredWindowAttributes(m_dim.get(), 0, alpha, LWA_ALPHA);
            m_dimAlpha = alpha;
        }
        m_distanceCard.Show(m_distanceCardAt, ToByte(opacity));
    }

    void ScreenHints::Undim()
    {
        m_distanceCard.Hide();
        ShowWindow(m_dim.get(), SW_HIDE);
        m_dimShown = false;
        m_undimAt.reset();
    }

    // A timer runs only while something is on the screen: it moves the label with the cursor and plays the fades.
    void ScreenHints::KeepTicking(bool needed)
    {
        if (needed == m_ticking)
        {
            return;
        }
        if (needed)
        {
            SetTimer(m_window.get(), kTickTimerId, USER_TIMER_MINIMUM, nullptr);
        }
        else
        {
            KillTimer(m_window.get(), kTickTimerId);
        }
        m_ticking = needed;
    }
}
