#include "pch.h"
#include "SettingsWindow.xaml.h"
#if __has_include("SettingsWindow.g.cpp")
#include "SettingsWindow.g.cpp"
#endif

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <iterator>
#include <string_view>
#include <utility>

#include <winrt/Microsoft.UI.Windowing.h>
#include <winrt/Windows.ApplicationModel.h>

#include "Applying.h"
#include "PoseText.h"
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
    using seentax::PoseLabel;
    using seentax::Settings;
    using winrt::Windows::ApplicationModel::StartupTask;
    using winrt::Windows::ApplicationModel::StartupTaskState;

    constexpr wchar_t kPressKeysText[] = L"Press the keys";
    constexpr wchar_t kUnusableShortcutText[] = L"Use Ctrl or Alt with a letter, a number or F1 to F12.";
    constexpr wchar_t kTakenShortcutText[] = L"Another app uses these keys, so they do nothing here. Choose other keys.";

    // The On or Off to the left of a switch, as in Windows Settings. Toggled also fires when code sets IsOn,
    // so the text follows the Engine's state too. The handler takes the switch from `sender` rather than
    // holding it, which would make the switch keep itself alive.
    void LabelSwitch(ToggleSwitch const& toggle, TextBlock const& label)
    {
        label.Text(toggle.IsOn() ? L"On" : L"Off");
        toggle.Toggled([label](Windows::Foundation::IInspectable const& sender, RoutedEventArgs const&) {
            label.Text(sender.as<ToggleSwitch>().IsOn() ? L"On" : L"Off");
        });
    }

    bool IsDown(int virtualKey)
    {
        return (GetKeyState(virtualKey) & 0x8000) != 0;
    }

    std::uint8_t ModifiersDown()
    {
        std::uint8_t modifiers = 0;
        modifiers |= IsDown(VK_CONTROL) ? seentax::Shortcut::kCtrl : 0;
        modifiers |= IsDown(VK_MENU) ? seentax::Shortcut::kAlt : 0;
        modifiers |= IsDown(VK_SHIFT) ? seentax::Shortcut::kShift : 0;
        return modifiers;
    }

    bool IsModifierKey(std::uint32_t key)
    {
        return key == VK_CONTROL || key == VK_MENU || key == VK_SHIFT || key == VK_LWIN || key == VK_RWIN || key == VK_LCONTROL ||
               key == VK_RCONTROL || key == VK_LMENU || key == VK_RMENU || key == VK_LSHIFT || key == VK_RSHIFT;
    }

    // The TaskId of the startup task in Package.appxmanifest.
    constexpr wchar_t kStartupTaskId[] = L"SeenTaxEngine";

    bool StartsWithWindows(StartupTaskState state)
    {
        return state == StartupTaskState::Enabled || state == StartupTaskState::EnabledByPolicy;
    }

    // Some states only Windows Settings or the organization can change; the app may not even ask.
    std::wstring_view StartupNoteFor(StartupTaskState state)
    {
        switch (state)
        {
        case StartupTaskState::DisabledByUser:
            return L"Turned off in Windows Settings > Apps > Startup. Turn it on there.";
        case StartupTaskState::DisabledByPolicy:
        case StartupTaskState::EnabledByPolicy:
            return L"Your organization sets this.";
        default:
            return {};
        }
    }

    // In DIPs (1/96 inch): room for the sidebar and a column of cards, and still fits a small laptop screen.
    constexpr double kWindowWidth = 880;
    constexpr double kWindowHeight = 600;

    constexpr std::array kAllPoses{
        Pose::Off, Pose::IndexTap, Pose::IndexDoubleTap, Pose::IndexHold, Pose::MiddleTap, Pose::MiddleDoubleTap, Pose::MiddleHold, Pose::Fist,
    };

    std::vector<Pose> ChoicesFor(PointerAction action)
    {
        std::vector<Pose> choices;
        std::ranges::copy_if(kAllPoses, std::back_inserter(choices), [action](Pose pose) { return seentax::Allows(action, pose); });
        return choices;
    }

    int32_t ChoiceIndex(PointerAction action, Pose pose)
    {
        const auto choices = ChoicesFor(action);
        const auto found = std::ranges::find(choices, pose);
        return found == choices.end() ? 0 : static_cast<int32_t>(found - choices.begin());
    }

    Pose ChoiceAt(PointerAction action, int32_t index)
    {
        const auto choices = ChoicesFor(action);
        return index >= 0 && static_cast<std::size_t>(index) < choices.size() ? choices[static_cast<std::size_t>(index)] : Pose::Off;
    }

    std::wstring StatusLine(seentax::EngineState const& state)
    {
        switch (state.cameraStatus)
        {
        case CameraStatus::Running:
            if (state.inferenceText.empty())
            {
                return std::format(L"{} \xB7 {:.0f} fps", state.cameraText, state.fps);
            }
            return std::format(L"{} \xB7 {:.0f} fps \xB7 {}", state.cameraText, state.fps, state.inferenceText);
        case CameraStatus::Starting:
            return L"Starting the camera";
        case CameraStatus::Failed:
            return L"The camera didn't start: " + state.cameraText;
        case CameraStatus::Off:
            break;
        }
        return L"Hand tracking is off";
    }

    std::wstring CalibrationLine(seentax::EngineState const& state)
    {
        switch (state.calibration)
        {
        case CalibrationStatus::Running:
            return std::format(L"Hold your hand still: {}", state.calibrationSecondsLeft);
        case CalibrationStatus::Done:
            return L"Pointer recentered";
        case CalibrationStatus::NoHand:
            return L"No hand in view, so nothing changed";
        case CalibrationStatus::None:
            break;
        }
        return {};
    }
}

namespace winrt::SeenTax::implementation
{
    void SettingsWindow::InitializeComponent()
    {
        SettingsWindowT::InitializeComponent();
        SetUpWindow();
        FillPoseChoices();
        ListenToControls();
        ShowStartupTask();
    }

    void SettingsWindow::SendRequestsTo(RequestSender send)
    {
        m_send = std::move(send);
    }

    void SettingsWindow::SetUpWindow()
    {
        ExtendsContentIntoTitleBar(true);
        SetTitleBar(WindowTitleBar());

        const auto window = AppWindow();
        window.SetIcon(Windows::ApplicationModel::Package::Current().InstalledPath() + L"\\SeenTax.ico");
        // Tall caption buttons are 48 high, the height SettingsWindow.xaml gives the TitleBar.
        window.TitleBar().PreferredHeightOption(TitleBarHeightOption::Tall);
        window.TitleBar().PreferredTheme(TitleBarTheme::UseDefaultAppMode);
        seentax::CenterOnScreen(window, kWindowWidth, kWindowHeight);
    }

    void SettingsWindow::BringToFront()
    {
        seentax::RestoreIfMinimized(AppWindow());
        Activate();
    }

    void SettingsWindow::FillPoseChoices()
    {
        for (const auto& entry : PoseBoxes())
        {
            const auto items = single_threaded_vector<Windows::Foundation::IInspectable>();
            for (const auto pose : ChoicesFor(entry.action))
            {
                items.Append(box_value(PoseLabel(pose)));
            }
            entry.box.ItemsSource(items);
            entry.box.SelectedIndex(ChoiceIndex(entry.action, seentax::kDefaultPoses[static_cast<std::size_t>(entry.action)]));
        }
    }

    void SettingsWindow::ListenToControls()
    {
        LabelSwitch(StartupSwitch(), StartupSwitchText());
        LabelSwitch(BusyHandSwitch(), BusyHandSwitchText());
        LabelSwitch(RealMouseSwitch(), RealMouseSwitchText());
        WindowTitleBar().PaneToggleRequested([this](TitleBar const&, IInspectable const&) { TogglePane(); });
        Sections().SelectionChanged([this](NavigationView const&, NavigationViewSelectionChangedEventArgs const&) { ShowSelectedSection(); });
        for (const auto& entry : PoseBoxes())
        {
            entry.box.SelectionChanged([this, action = entry.action](IInspectable const&, SelectionChangedEventArgs const&) { OnPoseChanged(action); });
        }
        CameraChoice().SelectionChanged([this](IInspectable const&, SelectionChangedEventArgs const&) {
            const auto index = CameraChoice().SelectedIndex();
            if (!m_applying && index >= 0 && static_cast<std::size_t>(index) < m_cameraIds.size())
            {
                Send(Change<&Settings::cameraId>(m_cameraIds[static_cast<std::size_t>(index)]));
            }
        });
        DeviceChoice().SelectionChanged([this](IInspectable const&, SelectionChangedEventArgs const&) {
            const auto index = DeviceChoice().SelectedIndex();
            if (!m_applying && index >= 0)
            {
                Send(Change<&Settings::inferenceDevice>(static_cast<seentax::InferenceDevice>(index)));
            }
        });
        RecalibrateButton().Click([this](IInspectable const&, RoutedEventArgs const&) { Send({ .recalibrate = true }); });
        IdlePauseChoice().SelectionChanged([this](IInspectable const&, SelectionChangedEventArgs const&) {
            const auto index = IdlePauseChoice().SelectedIndex();
            if (!m_applying && index >= 0)
            {
                Send(Change<&Settings::idlePause>(static_cast<seentax::IdlePause>(index)));
            }
        });
        BusyHandSwitch().Toggled([this](IInspectable const&, RoutedEventArgs const&) {
            if (!m_applying)
            {
                Send(Change<&Settings::busyHandCheck>(BusyHandSwitch().IsOn()));
            }
        });
        RealMouseSwitch().Toggled([this](IInspectable const&, RoutedEventArgs const&) {
            if (!m_applying)
            {
                Send(Change<&Settings::blockRealMouse>(RealMouseSwitch().IsOn()));
            }
        });
        // Clicking the shortcut starts recording; the next keys pressed with Ctrl or Alt become the shortcut.
        ShortcutButton().Click([this](IInspectable const&, RoutedEventArgs const&) { StartRecordingShortcut(); });
        ShortcutButton().PreviewKeyDown([this](IInspectable const&, KeyRoutedEventArgs const& args) {
            if (m_recordingShortcut)
            {
                args.Handled(true); // so Space or Enter doesn't click the button again
                RecordKey(static_cast<std::uint32_t>(args.Key()));
            }
        });
        ShortcutButton().LostFocus([this](IInspectable const&, RoutedEventArgs const&) { StopRecordingShortcut(); });
        StartupSwitch().Toggled([this](IInspectable const&, RoutedEventArgs const&) {
            if (!m_applying)
            {
                ChangeStartupTask(StartupSwitch().IsOn());
            }
        });
        Sections().SelectedItem(GesturesItem());
    }

    // The status line sits at the bottom of the sidebar; a closed sidebar has no room for it.
    void SettingsWindow::TogglePane()
    {
        const bool open = !Sections().IsPaneOpen();
        Sections().IsPaneOpen(open);
        StatusText().Visibility(open ? Visibility::Visible : Visibility::Collapsed);
    }

    // The sections are panels in this one window, not pages: a Page would be its own class, and these
    // controls and their code would have to be split across them.
    void SettingsWindow::ShowSelectedSection()
    {
        const auto selected = Sections().SelectedItem();
        const std::array sections{
            std::pair{ GesturesItem(), GesturesSection() },
            std::pair{ TrackingItem(), TrackingSection() },
            std::pair{ PointerItem(), PointerSection() },
        };
        for (const auto& [item, section] : sections)
        {
            section.Visibility(item == selected ? Visibility::Visible : Visibility::Collapsed);
        }
    }

    void SettingsWindow::ShowConnected(bool connected)
    {
        CameraChoice().IsEnabled(connected);
        DeviceChoice().IsEnabled(connected);
        IdlePauseChoice().IsEnabled(connected);
        BusyHandSwitch().IsEnabled(connected);
        RealMouseSwitch().IsEnabled(connected);
        ShortcutButton().IsEnabled(connected);
        for (const auto& entry : PoseBoxes())
        {
            entry.box.IsEnabled(connected);
        }
        if (!connected)
        {
            RecalibrateButton().IsEnabled(false);
            CalibrationText().Visibility(Visibility::Collapsed);
            StatusText().Text(L"Engine not running");
        }
    }

    void SettingsWindow::ApplySettings(seentax::EngineState const& state)
    {
        const seentax::Applying applying(m_applying);
        const auto& settings = state.settings;
        m_poses = settings.poses;
        DeviceChoice().SelectedIndex(static_cast<int32_t>(settings.inferenceDevice));
        IdlePauseChoice().SelectedIndex(static_cast<int32_t>(settings.idlePause));
        BusyHandSwitch().IsOn(settings.busyHandCheck);
        RealMouseSwitch().IsOn(settings.blockRealMouse);
        m_shortcutText = seentax::ToText(seentax::ShortcutOrDefault(settings.trackingShortcut));
        m_shortcutTaken = state.shortcutTaken;
        if (!m_recordingShortcut)
        {
            ShowShortcut(m_shortcutTaken ? kTakenShortcutText : L"");
        }
        for (const auto& entry : PoseBoxes())
        {
            entry.box.SelectedIndex(ChoiceIndex(entry.action, settings.poses[static_cast<std::size_t>(entry.action)]));
        }
        ShowCameraChoices(state.cameras, settings.cameraId);
    }

    void SettingsWindow::StartRecordingShortcut()
    {
        m_recordingShortcut = true;
        ShortcutButton().Content(box_value(kPressKeysText));
        ShowShortcutNote(L"");
    }

    void SettingsWindow::StopRecordingShortcut()
    {
        if (m_recordingShortcut)
        {
            m_recordingShortcut = false;
            ShowShortcut(m_shortcutTaken ? kTakenShortcutText : L"");
        }
    }

    // Ctrl, Alt and Shift alone wait for the key that comes with them. Esc puts the old shortcut back.
    // While recording, the current shortcut still turns hand tracking on or off: Windows gives it to the
    // Engine before this window sees it.
    void SettingsWindow::RecordKey(std::uint32_t key)
    {
        if (IsModifierKey(key))
        {
            return;
        }
        if (key == VK_ESCAPE)
        {
            StopRecordingShortcut();
            return;
        }
        const seentax::Shortcut shortcut{ ModifiersDown(), static_cast<std::uint8_t>(seentax::IsShortcutKey(key) ? key : 0) };
        if (!seentax::Usable(shortcut))
        {
            ShowShortcutNote(kUnusableShortcutText);
            return;
        }
        m_recordingShortcut = false;
        m_shortcutText = seentax::ToText(shortcut);
        m_shortcutTaken = false; // until the Engine says otherwise
        ShowShortcut(L"");
        Send(Change<&Settings::trackingShortcut>(m_shortcutText));
    }

    void SettingsWindow::ShowShortcut(std::wstring_view note)
    {
        ShortcutButton().Content(box_value(m_shortcutText));
        ShowShortcutNote(note);
    }

    void SettingsWindow::ShowShortcutNote(std::wstring_view note)
    {
        ShortcutNote().Text(hstring(note));
        ShortcutNote().Visibility(note.empty() ? Visibility::Collapsed : Visibility::Visible);
    }

    // Start with Windows isn't in settings.json: Windows keeps it, with the startup task in the package
    // manifest, so the Control Panel asks Windows directly and the Engine isn't involved.
    fire_and_forget SettingsWindow::ShowStartupTask()
    {
        const auto strong = get_strong();
        const auto task = co_await StartupTask::GetAsync(kStartupTaskId);
        ShowStartupState(task.State());
    }

    fire_and_forget SettingsWindow::ChangeStartupTask(bool on)
    {
        const auto strong = get_strong();
        const auto task = co_await StartupTask::GetAsync(kStartupTaskId);
        if (on)
        {
            // Windows may ask the user to confirm, or refuse (DisabledByUser), so the switch shows its answer.
            ShowStartupState(co_await task.RequestEnableAsync());
        }
        else
        {
            task.Disable();
            ShowStartupState(task.State());
        }
    }

    void SettingsWindow::ShowStartupState(StartupTaskState state)
    {
        const seentax::Applying applying(m_applying);
        StartupSwitch().IsOn(StartsWithWindows(state));
        const auto note = StartupNoteFor(state);
        StartupSwitch().IsEnabled(note.empty());
        StartupNote().Text(hstring(note));
        StartupNote().Visibility(note.empty() ? Visibility::Collapsed : Visibility::Visible);
    }

    void SettingsWindow::ShowCameraChoices(std::vector<seentax::CameraInfo> const& cameras, std::wstring const& chosenId)
    {
        std::vector<std::wstring> ids{ std::wstring() };
        for (const auto& camera : cameras)
        {
            ids.push_back(camera.id);
        }
        if (ids != m_cameraIds)
        {
            const auto items = CameraChoice().Items();
            items.Clear();
            items.Append(box_value(L"Default camera"));
            for (const auto& camera : cameras)
            {
                items.Append(box_value(hstring(camera.name)));
            }
            m_cameraIds = std::move(ids);
        }
        const auto chosen = std::ranges::find(m_cameraIds, chosenId);
        CameraChoice().SelectedIndex(chosen == m_cameraIds.end() ? 0 : static_cast<int32_t>(chosen - m_cameraIds.begin()));
    }

    void SettingsWindow::ShowStatus(seentax::EngineState const& state)
    {
        StatusText().Text(StatusLine(state));
        const auto calibration = CalibrationLine(state);
        CalibrationText().Text(calibration);
        CalibrationText().Visibility(calibration.empty() ? Visibility::Collapsed : Visibility::Visible);
        RecalibrateButton().IsEnabled(state.settings.trackingOn && state.cameraStatus == CameraStatus::Running && state.calibration != CalibrationStatus::Running);
    }

    void SettingsWindow::Send(seentax::EngineRequest request)
    {
        if (m_send)
        {
            m_send(std::move(request));
        }
    }

    std::array<SettingsWindow::PoseBox, 5> SettingsWindow::PoseBoxes()
    {
        return { { { PointerAction::LeftClick, LeftClickPose() },
                   { PointerAction::RightClick, RightClickPose() },
                   { PointerAction::DoubleClick, DoubleClickPose() },
                   { PointerAction::PressAndHold, HoldPose() },
                   { PointerAction::Scroll, ScrollPose() } } };
    }

    seentax::PoseBindings SettingsWindow::ChosenPoses()
    {
        auto poses = m_poses;
        for (const auto& entry : PoseBoxes())
        {
            poses[static_cast<std::size_t>(entry.action)] = ChoiceAt(entry.action, entry.box.SelectedIndex());
        }
        return poses;
    }

    void SettingsWindow::OnPoseChanged(PointerAction action)
    {
        if (m_applying)
        {
            return;
        }
        auto poses = ChosenPoses();
        const auto chosen = poses[static_cast<std::size_t>(action)];
        if (chosen != Pose::Off)
        {
            const seentax::Applying applying(m_applying);
            for (const auto& entry : PoseBoxes())
            {
                auto& pose = poses[static_cast<std::size_t>(entry.action)];
                if (entry.action != action && pose == chosen)
                {
                    pose = Pose::Off;
                    entry.box.SelectedIndex(0);
                }
            }
        }
        Send(Change<&Settings::poses>(poses));
    }
}
