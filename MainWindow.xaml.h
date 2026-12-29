#pragma once

#include "MainWindow.g.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <winrt/Windows.ApplicationModel.h>

#include "ControlMessages.h"
#include "EngineConnection.h"

namespace winrt::SeenTax::implementation
{
    // Owns the one Engine connection, and the settings menu under its Settings button.
    struct MainWindow : MainWindowT<MainWindow>
    {
        MainWindow() = default;

        // Named XAML elements only exist after the base InitializeComponent, so setup happens here.
        void InitializeComponent();

    private:
        using IInspectable = winrt::Windows::Foundation::IInspectable;
        using RoutedEventArgs = winrt::Microsoft::UI::Xaml::RoutedEventArgs;
        using MenuFlyoutSubItem = winrt::Microsoft::UI::Xaml::Controls::MenuFlyoutSubItem;
        using ToggleMenuFlyoutItem = winrt::Microsoft::UI::Xaml::Controls::ToggleMenuFlyoutItem;
        using StartupTaskState = winrt::Windows::ApplicationModel::StartupTaskState;

        void SetUpToolbarWindow();
        double Scale();
        double MeasureToolbarWidth();
        void FitWindowToContent();
        void FitWindowToToolbar();
        void MoveToTopCenter();
        void ListenToControls();
        void ListenToSettingsMenu();
        void FillChoiceMenus();
        void FillChoiceMenu(MenuFlyoutSubItem const& menu, hstring const& group, std::span<const std::wstring_view> labels,
                            std::function<void(std::size_t)> onChosen);
        void ShowChoice(MenuFlyoutSubItem const& menu, std::size_t chosen);
        void OnTrackingChosen();
        void ShowTracking(bool on);
        void MarkSelected(bool on);
        void ConnectToEngine();
        void ShowEngineState(std::optional<seentax::EngineState> const& state);
        void ShowConnected(bool connected);
        void EnableSettingsButton(bool trackingOn);
        void ApplySettings(seentax::EngineState const& state);
        void ShowStatus(seentax::EngineState const& state);
        void ShowCameraError(std::wstring const& text);
        void OpenRequested(seentax::PanelWindow window);
        void ShowSettingsMenu();
        void ShowCameraChoices(std::vector<seentax::CameraInfo> const& cameras, std::wstring const& chosenId);
        struct PoseItem
        {
            seentax::PointerAction action;
            ToggleMenuFlyoutItem item;
        };
        std::array<PoseItem, 4> PoseItems();
        seentax::PoseBindings ChosenPoses();
        winrt::fire_and_forget ShowStartupTask();
        winrt::fire_and_forget ChangeStartupTask(bool on);
        void ShowStartupState(StartupTaskState state);
        void Send(seentax::EngineRequest request);

        double m_toolbarWidth = 0;
        std::optional<seentax::EngineConnection> m_engine;
        std::optional<seentax::EngineState> m_state;
        std::uint64_t m_sentSeq = 0;
        bool m_applying = false;
        bool m_showSettingsOnceLoaded = false;
        seentax::PoseBindings m_poses = seentax::kDefaultPoses;
        std::vector<std::wstring> m_cameraIds;
        std::wstring m_cameraError; // empty while the camera works
    };
}

namespace winrt::SeenTax::factory_implementation
{
    struct MainWindow : MainWindowT<MainWindow, implementation::MainWindow>
    {
    };
}
