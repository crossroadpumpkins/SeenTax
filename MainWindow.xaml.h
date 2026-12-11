#pragma once

#include "MainWindow.g.h"

#include <cstdint>
#include <optional>

#include "ControlMessages.h"
#include "EngineConnection.h"
#include "InstructionsWindow.xaml.h"
#include "SettingsWindow.xaml.h"

namespace winrt::SeenTax::implementation
{
    // The toolbar, laid out like Snipping Tool's capture bar: a small always-on-top window with no title bar. It owns
    // the one connection to the Engine; the settings and instructions windows it opens show and send through it.
    struct MainWindow : MainWindowT<MainWindow>
    {
        MainWindow() = default;

        // Named XAML elements only exist after the base InitializeComponent, so setup happens here.
        void InitializeComponent();

    private:
        using IInspectable = winrt::Windows::Foundation::IInspectable;
        using RoutedEventArgs = winrt::Microsoft::UI::Xaml::RoutedEventArgs;

        void SetUpToolbarWindow();
        double Scale();
        double MeasureToolbarWidth();
        void FitWindowToContent();
        void MoveToTopCenter();
        void ListenToControls();
        void OnTrackingChosen();
        void ShowTracking(bool on);
        void MarkSelected(bool on);
        void ConnectToEngine();
        void ShowEngineState(std::optional<seentax::EngineState> const& state);
        void ShowConnected(bool connected);
        void EnableWindowButtons(bool trackingOn);
        void ApplySettings(seentax::EngineState const& state);
        void ShowStatus(seentax::EngineState const& state);
        void OpenRequested(seentax::PanelWindow window);
        void OpenSettings();
        void CloseSettings();
        void OpenInstructions();
        void CloseInstructions();
        void Send(seentax::EngineRequest request);

        double m_toolbarWidth = 0;
        std::optional<seentax::EngineConnection> m_engine;
        std::optional<seentax::EngineState> m_state;
        std::uint64_t m_sentSeq = 0;
        bool m_applying = false;
        // While those windows are open. The C++ classes, not the projected SeenTax::SettingsWindow and
        // SeenTax::InstructionsWindow, so the methods the toolbar calls on them need no IDL.
        com_ptr<SettingsWindow> m_settings;
        com_ptr<InstructionsWindow> m_instructions;
    };
}

namespace winrt::SeenTax::factory_implementation
{
    struct MainWindow : MainWindowT<MainWindow, implementation::MainWindow>
    {
    };
}
