#pragma once

#include "SettingsWindow.g.h"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include <winrt/Microsoft.UI.Xaml.Input.h>
#include <winrt/Windows.ApplicationModel.h>

#include "ControlMessages.h"

namespace winrt::SeenTax::implementation
{
    // The settings, in a window of their own with a list of sections on the left. It never talks to the
    // Engine: the toolbar (MainWindow) owns the one connection, passes each Engine state on and sends this
    // window's requests, so every request is numbered in one place (MainWindow::Send).
    struct SettingsWindow : SettingsWindowT<SettingsWindow>
    {
        using RequestSender = std::function<void(seentax::EngineRequest)>;

        SettingsWindow() = default;

        // Named XAML elements only exist after the base InitializeComponent, so setup happens here.
        void InitializeComponent();

        // For the toolbar, on the UI thread.
        void SendRequestsTo(RequestSender send);
        void ShowConnected(bool connected);
        void ApplySettings(seentax::EngineState const& state);
        void ShowStatus(seentax::EngineState const& state);
        void BringToFront();

    private:
        using ComboBox = winrt::Microsoft::UI::Xaml::Controls::ComboBox;
        using IInspectable = winrt::Windows::Foundation::IInspectable;
        using RoutedEventArgs = winrt::Microsoft::UI::Xaml::RoutedEventArgs;
        using SelectionChangedEventArgs = winrt::Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs;
        using KeyRoutedEventArgs = winrt::Microsoft::UI::Xaml::Input::KeyRoutedEventArgs;

        void SetUpWindow();
        void FillPoseChoices();
        void ListenToControls();
        void TogglePane();
        void ShowSelectedSection();
        void ShowCameraChoices(std::vector<seentax::CameraInfo> const& cameras, std::wstring const& chosenId);
        void StartRecordingShortcut();
        void StopRecordingShortcut();
        void RecordKey(std::uint32_t key);
        void ShowShortcut(std::wstring_view note);
        void ShowShortcutNote(std::wstring_view note);
        winrt::fire_and_forget ShowStartupTask();
        winrt::fire_and_forget ChangeStartupTask(bool on);
        void ShowStartupState(winrt::Windows::ApplicationModel::StartupTaskState state);
        void Send(seentax::EngineRequest request);
        struct PoseBox
        {
            seentax::PointerAction action;
            ComboBox box;
        };
        std::array<PoseBox, 5> PoseBoxes();
        seentax::PoseBindings ChosenPoses();
        void OnPoseChanged(seentax::PointerAction action);

        RequestSender m_send;
        // As last applied. A change starts from these, which keeps the Minimize pose: it has no box here.
        seentax::PoseBindings m_poses = seentax::kDefaultPoses;
        bool m_applying = false;
        std::vector<std::wstring> m_cameraIds;
        std::wstring m_shortcutText = L"Ctrl+Alt+H"; // as last applied or chosen
        bool m_shortcutTaken = false;
        bool m_recordingShortcut = false;
    };
}

namespace winrt::SeenTax::factory_implementation
{
    struct SettingsWindow : SettingsWindowT<SettingsWindow, implementation::SettingsWindow>
    {
    };
}
