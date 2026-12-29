#include "pch.h"
#include "MainWindow.xaml.h"
#if __has_include("MainWindow.g.cpp")
#include "MainWindow.g.cpp"
#endif

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include <winrt/Microsoft.UI.Windowing.h>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Graphics.h>

#include "Applying.h"
#include "Shortcut.h"
#include "WindowPlacement.h"

using namespace winrt;
using namespace Microsoft::UI::Windowing;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;

namespace
{
    using seentax::CalibrationStatus;
    using seentax::CameraStatus;
    using seentax::Change;
    using seentax::PointerAction;
    using seentax::Pose;
    using seentax::Settings;
    using winrt::Windows::ApplicationModel::StartupTask;
    using winrt::Windows::ApplicationModel::StartupTaskState;

    // In DIPs (1/96 inch). The width is a first guess, used until the toolbar has loaded and can be measured.
    constexpr double kEstimatedToolbarWidth = 242;
    constexpr double kToolbarHeight = 48; // the Toolbar grid's height in MainWindow.xaml
    constexpr double kScreenTopMargin = 12; // as far below the top of the screen as Snipping Tool's capture bar

    constexpr wchar_t kStartupTaskId[] = L"SeenTaxEngine"; // the TaskId of the startup task in Package.appxmanifest
    constexpr std::array<std::wstring_view, 3> kDeviceLabels{ L"Auto", L"CPU", L"GPU" };     // in InferenceDevice order
    constexpr std::array<std::wstring_view, 4> kIdlePauseLabels{ L"Never", L"After 5 minutes", L"After 10 minutes",
                                                                 L"After 30 minutes" }; // in IdlePause order

    // Each action takes one pose besides Off (Allows), so its menu item is a plain on/off.
    Pose PoseFor(PointerAction action)
    {
        for (std::size_t i = 1; i < seentax::kPoseCount; ++i)
        {
            if (seentax::Allows(action, static_cast<Pose>(i)))
            {
                return static_cast<Pose>(i);
            }
        }
        return Pose::Off;
    }

    bool StartsWithWindows(StartupTaskState state)
    {
        return state == StartupTaskState::Enabled || state == StartupTaskState::EnabledByPolicy;
    }

    // Some states only Windows Settings or the organization can change; the app may not even ask.
    std::wstring StartupText(StartupTaskState state)
    {
        switch (state)
        {
        case StartupTaskState::DisabledByUser:
            return L"Start with Windows (turned off in Windows Settings > Apps > Startup)";
        case StartupTaskState::DisabledByPolicy:
        case StartupTaskState::EnabledByPolicy:
            return L"Start with Windows (set by your organization)";
        default:
            return L"Start with Windows";
        }
    }

    std::wstring RecenterText(seentax::EngineState const& state)
    {
        switch (state.calibration)
        {
        case CalibrationStatus::Running:
            return std::format(L"Recenter pointer: hold your hand still, {}", state.calibrationSecondsLeft);
        case CalibrationStatus::Done:
            return L"Recenter pointer (done)";
        case CalibrationStatus::NoHand:
            return L"Recenter pointer (no hand in view, nothing changed)";
        case CalibrationStatus::None:
            break;
        }
        return L"Recenter pointer";
    }

    std::wstring ShortcutText(seentax::EngineState const& state)
    {
        const auto keys = seentax::ToText(seentax::ShortcutOrDefault(state.settings.trackingShortcut));
        return L"Turn hand tracking on or off: " + keys + (state.shortcutTaken ? L" (another app uses these keys)" : L"");
    }
}

namespace winrt::SeenTax::implementation
{
    void MainWindow::InitializeComponent()
    {
        MainWindowT::InitializeComponent();
        SetUpToolbarWindow();
        FillChoiceMenus();
        ListenToControls();
        ShowStartupTask();
        ConnectToEngine();
    }

    void MainWindow::SetUpToolbarWindow()
    {
        // With the content in the title bar's place, SetTitleBar names the part that moves the window: the grip.
        ExtendsContentIntoTitleBar(true);
        SetTitleBar(DragHandle());

        const auto window = AppWindow();
        window.SetIcon(Windows::ApplicationModel::Package::Current().InstalledPath() + L"\\SeenTax.ico");
        if (const auto presenter = window.Presenter().try_as<OverlappedPresenter>())
        {
            presenter.IsMaximizable(false);
            presenter.IsMinimizable(false);
            presenter.IsResizable(false);
            presenter.IsAlwaysOnTop(true);
            // A border but no title bar, so no caption buttons: the toolbar has a Close button of its own.
            presenter.SetBorderAndTitleBar(true, false);
        }

        m_toolbarWidth = kEstimatedToolbarWidth;
        FitWindowToContent();
        MoveToTopCenter();
        Toolbar().Loaded([this](IInspectable const&, RoutedEventArgs const&) {
            FitWindowToToolbar();
            if (std::exchange(m_showSettingsOnceLoaded, false))
            {
                ShowSettingsMenu();
            }
        });
    }

    // AppWindow works in physical pixels. Before the content has loaded, the window is still on the main
    // monitor, so the system scale applies.
    double MainWindow::Scale()
    {
        const auto root = Content().XamlRoot();
        return root ? root.RasterizationScale() : GetDpiForSystem() / 96.0;
    }

    // The width the controls need. The line that stands in for them while the Engine is away doesn't count: a
    // longer one is cut short (CharacterEllipsis) instead.
    double MainWindow::MeasureToolbarWidth()
    {
        const auto message = EngineMissingText();
        const auto visibility = message.Visibility();
        message.Visibility(Visibility::Collapsed);
        Toolbar().Measure({ std::numeric_limits<float>::infinity(), static_cast<float>(kToolbarHeight) });
        message.Visibility(visibility);
        return Toolbar().DesiredSize().Width;
    }

    // The window is the toolbar and nothing else, so its client area gets the toolbar's size. It grows or shrinks
    // by the same amount on both sides, so a toolbar in the middle of the screen stays there when the measured
    // width replaces the first guess.
    void MainWindow::FitWindowToContent()
    {
        const auto window = AppWindow();
        const double scale = Scale();
        const auto position = window.Position();
        const auto size = window.Size();
        const auto client = window.ClientSize();
        const int32_t width = seentax::ToPixels(m_toolbarWidth, scale) + size.Width - client.Width;
        const int32_t height = seentax::ToPixels(kToolbarHeight, scale) + size.Height - client.Height;
        window.MoveAndResize({ position.X + (size.Width - width) / 2, position.Y, width, height });
    }

    void MainWindow::FitWindowToToolbar()
    {
        m_toolbarWidth = MeasureToolbarWidth();
        FitWindowToContent();
    }

    // Where Snipping Tool's capture bar is: the top middle of the screen.
    void MainWindow::MoveToTopCenter()
    {
        const auto window = AppWindow();
        const auto workArea = DisplayArea::GetFromWindowId(window.Id(), DisplayAreaFallback::Primary).WorkArea();
        window.Move({ workArea.X + (workArea.Width - window.Size().Width) / 2,
                      workArea.Y + seentax::ToPixels(kScreenTopMargin, Scale()) });
    }

    void MainWindow::ListenToControls()
    {
        TrackingSelector().SelectionChanged([this](SelectorBar const&, SelectorBarSelectionChangedEventArgs const&) { OnTrackingChosen(); });
        CloseButton().Click([this](IInspectable const&, RoutedEventArgs const&) { Close(); });
        ListenToSettingsMenu();
    }

    // Click, not Checked: only the user raises it, so applying the Engine's state doesn't send it back.
    void MainWindow::ListenToSettingsMenu()
    {
        for (const auto& entry : PoseItems())
        {
            entry.item.Click([this](IInspectable const&, RoutedEventArgs const&) { Send(Change<&Settings::poses>(ChosenPoses())); });
        }
        RecenterItem().Click([this](IInspectable const&, RoutedEventArgs const&) { Send({ .recalibrate = true }); });
        RealMouseItem().Click([this](IInspectable const&, RoutedEventArgs const&) {
            Send(Change<&Settings::blockRealMouse>(RealMouseItem().IsChecked()));
        });
        StartupItem().Click([this](IInspectable const&, RoutedEventArgs const&) { ChangeStartupTask(StartupItem().IsChecked()); });
    }

    void MainWindow::FillChoiceMenus()
    {
        FillChoiceMenu(DeviceMenu(), L"Device", kDeviceLabels, [this](std::size_t index) {
            Send(Change<&Settings::inferenceDevice>(static_cast<seentax::InferenceDevice>(index)));
        });
        FillChoiceMenu(IdlePauseMenu(), L"IdlePause", kIdlePauseLabels, [this](std::size_t index) {
            Send(Change<&Settings::idlePause>(static_cast<seentax::IdlePause>(index)));
        });
    }

    void MainWindow::FillChoiceMenu(MenuFlyoutSubItem const& menu, hstring const& group, std::span<const std::wstring_view> labels,
                                    std::function<void(std::size_t)> onChosen)
    {
        menu.Items().Clear();
        for (std::size_t index = 0; index < labels.size(); ++index)
        {
            RadioMenuFlyoutItem item;
            item.Text(hstring(labels[index]));
            item.GroupName(group);
            item.Click([onChosen, index](IInspectable const&, RoutedEventArgs const&) { onChosen(index); });
            menu.Items().Append(item);
        }
    }

    void MainWindow::ShowChoice(MenuFlyoutSubItem const& menu, std::size_t chosen)
    {
        const auto items = menu.Items();
        for (uint32_t index = 0; index < items.Size(); ++index)
        {
            items.GetAt(index).as<RadioMenuFlyoutItem>().IsChecked(index == chosen);
        }
    }

    void MainWindow::OnTrackingChosen()
    {
        const auto selected = TrackingSelector().SelectedItem();
        if (!selected)
        {
            // Ctrl+click can unselect the selected segment, but the switch always shows one of its two: the one
            // from the Engine's last state comes back, once this event is over.
            DispatcherQueue().TryEnqueue([weak = get_weak()] {
                if (const auto self = weak.get())
                {
                    const seentax::Applying applying(self->m_applying);
                    self->ShowTracking(!self->m_state || self->m_state->settings.trackingOn);
                }
            });
            return;
        }
        const bool on = selected == TrackingOnItem();
        MarkSelected(on);
        if (!m_applying)
        {
            Send(Change<&Settings::trackingOn>(on));
        }
    }

    void MainWindow::ShowTracking(bool on)
    {
        TrackingSelector().SelectedItem(on ? TrackingOnItem() : TrackingOffItem());
        // Also here: selecting the segment that is already selected raises no SelectionChanged.
        MarkSelected(on);
    }

    // The raised tile goes behind the selected segment: the left half of the switch's box for on, the right for off
    // (MainWindow.xaml says why the tile isn't the segment's own).
    void MainWindow::MarkSelected(bool on)
    {
        Grid::SetColumn(SelectedSegmentTile(), on ? 0 : 1);
    }

    // The connection reports from its own thread; the controls may only be changed on the UI thread.
    void MainWindow::ConnectToEngine()
    {
        const auto show = [weak = get_weak(), queue = DispatcherQueue()](std::optional<seentax::EngineState> state) {
            queue.TryEnqueue([weak, state] {
                if (const auto self = weak.get())
                {
                    self->ShowEngineState(state);
                }
            });
        };
        const auto pipeName = seentax::ControlPipeName(seentax::CurrentSessionId());
        try
        {
            seentax::StartEngine(pipeName);
        }
        catch (const winrt::hresult_error& error)
        {
            const hstring message = L"Couldn't start the Engine: " + error.message();
            EngineMissingText().Text(message);
            ToolTipService::SetToolTip(EngineMissingText(), box_value(message));
        }
        m_engine.emplace(
            pipeName, seentax::kMaxMessageBytes,
            [show](std::span<const std::byte> message) {
                if (const auto state = seentax::ParseEngineState({ reinterpret_cast<const char*>(message.data()), message.size() }))
                {
                    show(state);
                }
            },
            [show] { show(std::nullopt); });
    }

    void MainWindow::ShowEngineState(std::optional<seentax::EngineState> const& state)
    {
        if (!state)
        {
            m_state.reset();
            m_sentSeq = 0;
            ShowConnected(false);
            return;
        }
        const bool connecting = !m_state;
        m_state = state;
        if (connecting)
        {
            ShowConnected(true);
        }
        if (state->seq >= m_sentSeq)
        {
            m_sentSeq = state->seq;
            ApplySettings(*state);
        }
        ShowStatus(*state);
        OpenRequested(state->open);
    }

    // The Engine's tray menu asks for this. Each request comes in one message only, whatever its seq.
    void MainWindow::OpenRequested(seentax::PanelWindow window)
    {
        switch (window)
        {
        case seentax::PanelWindow::Settings:
            if (Toolbar().IsLoaded())
            {
                ShowSettingsMenu();
            }
            else
            {
                m_showSettingsOnceLoaded = true;
            }
            break;
        case seentax::PanelWindow::None:
            break;
        }
    }

    void MainWindow::ShowSettingsMenu()
    {
        seentax::RestoreIfMinimized(AppWindow());
        Activate();
        if (SettingsButton().IsEnabled())
        {
            SettingsMenu().ShowAt(SettingsButton());
        }
    }

    void MainWindow::ShowConnected(bool connected)
    {
        EngineControls().Opacity(connected ? 1.0 : 0.0);
        EngineControls().IsHitTestVisible(connected);
        EngineMissingText().Visibility(connected ? Visibility::Collapsed : Visibility::Visible);
        TrackingSelector().IsEnabled(connected);
        if (!connected)
        {
            EnableSettingsButton(false); // no Engine, no hand tracking; once connected, ApplySettings says
            ShowCameraError({});
        }
    }

    // Settings opens only while hand tracking is on, as the Engine reports it, not as the switch shows a change
    // still on its way.
    void MainWindow::EnableSettingsButton(bool trackingOn)
    {
        SettingsButton().IsEnabled(trackingOn);
        if (!trackingOn)
        {
            SettingsMenu().Hide();
        }
    }

    void MainWindow::ApplySettings(seentax::EngineState const& state)
    {
        const seentax::Applying applying(m_applying);
        const auto& settings = state.settings;
        ShowTracking(settings.trackingOn);
        EnableSettingsButton(settings.trackingOn);
        m_poses = settings.poses;
        for (const auto& entry : PoseItems())
        {
            entry.item.IsChecked(settings.poses[static_cast<std::size_t>(entry.action)] != Pose::Off);
        }
        ShowCameraChoices(state.cameras, settings.cameraId);
        ShowChoice(DeviceMenu(), static_cast<std::size_t>(settings.inferenceDevice));
        ShowChoice(IdlePauseMenu(), static_cast<std::size_t>(settings.idlePause));
        RealMouseItem().IsChecked(settings.blockRealMouse);
        ShortcutItem().Text(ShortcutText(state));
    }

    void MainWindow::ShowStatus(seentax::EngineState const& state)
    {
        RecenterItem().Text(RecenterText(state));
        RecenterItem().IsEnabled(state.settings.trackingOn && state.cameraStatus == CameraStatus::Running &&
                                 state.calibration != CalibrationStatus::Running);
        ShowCameraError(state.cameraStatus == CameraStatus::Failed ? state.cameraText : std::wstring());
    }

    void MainWindow::ShowCameraError(std::wstring const& text)
    {
        if (text == m_cameraError)
        {
            return;
        }
        m_cameraError = text;
        if (text.empty())
        {
            CameraErrorButton().Flyout().Hide();
        }
        else
        {
            CameraErrorText().Text(text);
        }
        CameraErrorButton().Visibility(text.empty() ? Visibility::Collapsed : Visibility::Visible);
        if (Toolbar().IsLoaded())
        {
            FitWindowToToolbar();
        }
    }

    // The first choice is always the default camera, whose id is empty.
    void MainWindow::ShowCameraChoices(std::vector<seentax::CameraInfo> const& cameras, std::wstring const& chosenId)
    {
        std::vector<std::wstring> ids{ std::wstring() };
        std::vector<std::wstring> names{ L"Default camera" };
        for (const auto& camera : cameras)
        {
            ids.push_back(camera.id);
            names.push_back(camera.name);
        }
        if (ids != m_cameraIds)
        {
            const std::vector<std::wstring_view> labels(names.begin(), names.end());
            FillChoiceMenu(CameraMenu(), L"Camera", labels, [this](std::size_t index) {
                if (index < m_cameraIds.size())
                {
                    Send(Change<&Settings::cameraId>(m_cameraIds[index]));
                }
            });
            m_cameraIds = std::move(ids);
        }
        const auto chosen = std::ranges::find(m_cameraIds, chosenId);
        ShowChoice(CameraMenu(), chosen == m_cameraIds.end() ? 0 : static_cast<std::size_t>(chosen - m_cameraIds.begin()));
    }

    std::array<MainWindow::PoseItem, 4> MainWindow::PoseItems()
    {
        return { { { PointerAction::LeftClick, LeftClickItem() },
                   { PointerAction::RightClick, RightClickItem() },
                   { PointerAction::PressAndHold, HoldItem() },
                   { PointerAction::Scroll, ScrollItem() } } };
    }

    // Starts from the last applied poses, which keep Minimize: it has no item here.
    seentax::PoseBindings MainWindow::ChosenPoses()
    {
        auto poses = m_poses;
        for (const auto& entry : PoseItems())
        {
            poses[static_cast<std::size_t>(entry.action)] = entry.item.IsChecked() ? PoseFor(entry.action) : Pose::Off;
        }
        return poses;
    }

    // Start with Windows isn't in settings.json: Windows keeps it, with the startup task in the package
    // manifest, so the Control Panel asks Windows directly and the Engine isn't involved.
    fire_and_forget MainWindow::ShowStartupTask()
    {
        const auto strong = get_strong();
        const auto task = co_await StartupTask::GetAsync(kStartupTaskId);
        ShowStartupState(task.State());
    }

    fire_and_forget MainWindow::ChangeStartupTask(bool on)
    {
        const auto strong = get_strong();
        const auto task = co_await StartupTask::GetAsync(kStartupTaskId);
        if (on)
        {
            // Windows may ask the user to confirm, or refuse (DisabledByUser), so the item shows its answer.
            ShowStartupState(co_await task.RequestEnableAsync());
        }
        else
        {
            task.Disable();
            ShowStartupState(task.State());
        }
    }

    void MainWindow::ShowStartupState(StartupTaskState state)
    {
        StartupItem().IsChecked(StartsWithWindows(state));
        StartupItem().Text(StartupText(state));
        StartupItem().IsEnabled(state != StartupTaskState::DisabledByUser && state != StartupTaskState::DisabledByPolicy &&
                                state != StartupTaskState::EnabledByPolicy);
    }

    void MainWindow::Send(seentax::EngineRequest request)
    {
        if (!m_engine || !m_state)
        {
            return;
        }
        request.seq = m_sentSeq + 1;
        const auto json = seentax::ToJson(request);
        if (m_engine->Send(std::as_bytes(std::span(json))))
        {
            m_sentSeq = request.seq;
        }
    }
}
