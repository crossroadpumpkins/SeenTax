#include "pch.h"
#include "InstructionsWindow.xaml.h"
#if __has_include("InstructionsWindow.g.cpp")
#include "InstructionsWindow.g.cpp"
#endif

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <format>
#include <string>

#include <commctrl.h> // SetWindowSubclass
#include <winrt/Microsoft.UI.Interop.h> // GetWindowFromWindowId
#include <winrt/Microsoft.UI.Xaml.Automation.Peers.h>
#include <winrt/Microsoft.UI.Xaml.Input.h>
#include <winrt/Windows.ApplicationModel.h>

#include "PoseText.h"
#include "WindowPlacement.h"

#pragma comment(lib, "comctl32") // SetWindowSubclass

using namespace winrt;
using namespace Microsoft::UI::Windowing;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Automation::Peers;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Controls::Primitives;
using namespace Microsoft::UI::Xaml::Input;

namespace
{
    using seentax::CameraStatus;
    using seentax::PointerAction;
    using seentax::Pose;

    // In DIPs (1/96 inch): the gesture cards and a 4:3 camera view side by side.
    constexpr double kWindowWidth = 1040;
    constexpr double kWindowHeight = 720;

    // The square counts as dragged once it moved this far (DIPs), so pressing it without moving isn't a drag.
    constexpr double kDragDistance = 24;
    // The hand's scroll sends one wheel notch at a time, and each notch changes the list's view, so only
    // scrolling that starts again after this pause is a new try.
    constexpr std::chrono::milliseconds kScrollPause{ 800 };
    constexpr int kScrollLineCount = 30;
    // With its procedure, it names this window's one subclass (WatchMessages).
    constexpr UINT_PTR kSubclassId = 1;

    hstring CameraMessage(seentax::EngineState const& state)
    {
        switch (state.cameraStatus)
        {
        case CameraStatus::Running:
            return {};
        case CameraStatus::Starting:
            return L"Starting the camera";
        case CameraStatus::Failed:
            return L"The camera didn't start";
        case CameraStatus::Off:
            break;
        }
        return L"Hand tracking is off";
    }

    // The pose's how-to (PoseText.h), plus what the hand does next for the actions that go on after the pose.
    hstring HowTo(PointerAction action, Pose pose)
    {
        const auto howTo = seentax::PoseHowTo(pose);
        if (pose == Pose::Off)
        {
            return howTo;
        }
        switch (action)
        {
        case PointerAction::PressAndHold:
            return howTo + L" Move your hand to drag, then let go.";
        case PointerAction::Scroll:
            return howTo + L" Then move your hand up or down.";
        case PointerAction::MinimizeWindow:
            return howTo + L" The window in front is minimized. To try it here, turn on Practice here first: this window then stays on screen and shows that it worked.";
        default:
            return howTo;
        }
    }

    void ShowPose(TextBlock const& label, TextBlock const& howTo, PointerAction action, seentax::PoseBindings const& poses)
    {
        const auto pose = poses[static_cast<std::size_t>(action)];
        label.Text(seentax::PoseLabel(pose));
        howTo.Text(HowTo(action, pose));
    }

    // The card's result line. It counts the tries, so the line changes every time, not only the first.
    void ShowWorked(TextBlock const& result, int& tries)
    {
        ++tries;
        result.Text(tries == 1 ? std::wstring(L"It worked.") : std::format(L"It worked {} times.", tries));
        result.Visibility(Visibility::Visible);
        // ResultStyle makes the line a live region; this event is what makes a screen reader read it out.
        if (const auto peer = FrameworkElementAutomationPeer::CreatePeerForElement(result))
        {
            peer.RaiseAutomationEvent(AutomationEvents::LiveRegionChanged);
        }
    }
}

namespace winrt::SeenTax::implementation
{
    void InstructionsWindow::InitializeComponent()
    {
        InstructionsWindowT::InitializeComponent();
        SetUpWindow();
        FillScrollList();
        ShowPoses(seentax::kDefaultPoses);
        ListenToPractice();
        // The camera view's connection keeps looking for the Engine while it isn't running, so it starts once,
        // here, and stops when the window closes.
        Camera().Start();
    }

    void InstructionsWindow::SetUpWindow()
    {
        ExtendsContentIntoTitleBar(true);
        SetTitleBar(WindowTitleBar());

        const auto window = AppWindow();
        window.SetIcon(Windows::ApplicationModel::Package::Current().InstalledPath() + L"\\SeenTax.ico");
        // Tall caption buttons are 48 high, the height InstructionsWindow.xaml gives the TitleBar.
        window.TitleBar().PreferredHeightOption(TitleBarHeightOption::Tall);
        window.TitleBar().PreferredTheme(TitleBarTheme::UseDefaultAppMode);
        seentax::CenterOnScreen(window, kWindowWidth, kWindowHeight);
        // The fist minimizes with a WM_SYSCOMMAND message, and AppWindow has no event that could turn a minimize
        // down, so the Minimize practice watches this window's messages itself.
        m_window = Microsoft::UI::GetWindowFromWindowId(window.Id());
        SetWindowSubclass(m_window, WatchMessages, kSubclassId, reinterpret_cast<DWORD_PTR>(this));
        Closed([this](IInspectable const&, WindowEventArgs const&) {
            // The subclass holds a plain pointer to this object, so it goes first.
            RemoveWindowSubclass(m_window, WatchMessages, kSubclassId);
            Camera().Stop();
        });
    }

    void InstructionsWindow::BringToFront()
    {
        seentax::RestoreIfMinimized(AppWindow());
        Activate();
    }

    // Once connected, ShowStatus says what the camera is doing.
    void InstructionsWindow::ShowConnected(bool connected)
    {
        if (!connected)
        {
            Camera().ShowMessage(L"Engine not running");
        }
    }

    void InstructionsWindow::ApplySettings(seentax::EngineState const& state)
    {
        ShowPoses(state.settings.poses);
    }

    void InstructionsWindow::ShowStatus(seentax::EngineState const& state)
    {
        Camera().ShowMessage(CameraMessage(state));
    }

    // From the poses the Engine uses now, so the cards match what the Settings window picked.
    void InstructionsWindow::ShowPoses(seentax::PoseBindings const& poses)
    {
        ShowPose(LeftClickPose(), LeftClickHowTo(), PointerAction::LeftClick, poses);
        ShowPose(RightClickPose(), RightClickHowTo(), PointerAction::RightClick, poses);
        ShowPose(DoubleClickPose(), DoubleClickHowTo(), PointerAction::DoubleClick, poses);
        ShowPose(HoldPose(), HoldHowTo(), PointerAction::PressAndHold, poses);
        ShowPose(ScrollPose(), ScrollHowTo(), PointerAction::Scroll, poses);
        ShowPose(MinimizePose(), MinimizeHowTo(), PointerAction::MinimizeWindow, poses);
    }

    void InstructionsWindow::FillScrollList()
    {
        const auto lines = ScrollLines().Children();
        for (int line = 1; line <= kScrollLineCount; ++line)
        {
            TextBlock text;
            text.Text(std::format(L"Line {}", line));
            lines.Append(text);
        }
    }

    // Each practice area listens for the mouse input its gesture makes, so it also reacts to the real mouse.
    void InstructionsWindow::ListenToPractice()
    {
        MoveArea().PointerEntered([this](IInspectable const&, PointerRoutedEventArgs const&) { ShowWorked(MoveResult(), m_tries.move); });
        LeftClickArea().Tapped([this](IInspectable const&, TappedRoutedEventArgs const&) { ShowWorked(LeftClickResult(), m_tries.leftClick); });
        RightClickArea().RightTapped([this](IInspectable const&, RightTappedRoutedEventArgs const&) { ShowWorked(RightClickResult(), m_tries.rightClick); });
        DoubleClickArea().DoubleTapped([this](IInspectable const&, DoubleTappedRoutedEventArgs const&) { ShowWorked(DoubleClickResult(), m_tries.doubleClick); });
        ScrollList().ViewChanged([this](IInspectable const&, ScrollViewerViewChangedEventArgs const&) { OnScrolled(); });
        ListenToDrag();
        ListenToMinimizePractice();
    }

    // A Thumb reports how far the pointer moved while the button is down; moving the square is up to us.
    void InstructionsWindow::ListenToDrag()
    {
        DragThumb().DragStarted([this](IInspectable const&, DragStartedEventArgs const&) {
            m_dragFromLeft = Canvas::GetLeft(DragThumb());
            m_dragFromTop = Canvas::GetTop(DragThumb());
        });
        DragThumb().DragDelta([this](IInspectable const&, DragDeltaEventArgs const& args) { MoveSquare(args.HorizontalChange(), args.VerticalChange()); });
        DragThumb().DragCompleted([this](IInspectable const&, DragCompletedEventArgs const&) {
            const double moved = std::hypot(Canvas::GetLeft(DragThumb()) - m_dragFromLeft, Canvas::GetTop(DragThumb()) - m_dragFromTop);
            if (moved >= kDragDistance)
            {
                ShowWorked(HoldResult(), m_tries.drag);
            }
        });
    }

    // Kept inside its area, so it can't be dragged out of sight.
    void InstructionsWindow::MoveSquare(double right, double down)
    {
        const auto square = DragThumb();
        // (std::max) in parentheses: <windows.h> defines a max macro that would otherwise replace it.
        const double maxLeft = (std::max)(DragCanvas().ActualWidth() - square.ActualWidth(), 0.0);
        const double maxTop = (std::max)(DragCanvas().ActualHeight() - square.ActualHeight(), 0.0);
        Canvas::SetLeft(square, std::clamp(Canvas::GetLeft(square) + right, 0.0, maxLeft));
        Canvas::SetTop(square, std::clamp(Canvas::GetTop(square) + down, 0.0, maxTop));
    }

    void InstructionsWindow::OnScrolled()
    {
        const auto now = Clock::now();
        if (now - m_lastScroll > kScrollPause)
        {
            ShowWorked(ScrollResult(), m_tries.scroll);
        }
        m_lastScroll = now;
    }

    // The fist minimizes the window in front, and after a click on Practice here that is this one. While the button
    // is on, the next minimize of this window is turned down instead: from the fist, or from its own minimize button.
    void InstructionsWindow::ListenToMinimizePractice()
    {
        MinimizePractice().Checked([this](IInspectable const&, RoutedEventArgs const&) {
            m_catchMinimize = true;
            MinimizePractice().Content(box_value(L"Make a fist now"));
        });
        MinimizePractice().Unchecked([this](IInspectable const&, RoutedEventArgs const&) {
            m_catchMinimize = false;
            MinimizePractice().Content(box_value(L"Practice here"));
        });
    }

    LRESULT CALLBACK InstructionsWindow::WatchMessages(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR self)
    {
        // Windows keeps the low four bits of a WM_SYSCOMMAND's wParam for itself, so they're masked off.
        const bool minimize = message == WM_SYSCOMMAND && (wParam & 0xFFF0) == SC_MINIMIZE;
        if (minimize && reinterpret_cast<InstructionsWindow*>(self)->CatchMinimize())
        {
            return 0; // handled: the message stops here, and the window isn't minimized
        }
        return DefSubclassProc(window, message, wParam, lParam);
    }

    bool InstructionsWindow::CatchMinimize()
    {
        if (!m_catchMinimize)
        {
            return false;
        }
        MinimizePractice().IsChecked(false);
        ShowWorked(MinimizeResult(), m_tries.minimize);
        return true;
    }
}
