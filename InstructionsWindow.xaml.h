#pragma once

#include "InstructionsWindow.g.h"

#include <chrono>

#include <windows.h> // HWND and the window message types; pch.h has it too, this keeps the header complete on its own
#include <winrt/Microsoft.UI.Windowing.h>

#include "ControlMessages.h"

namespace winrt::SeenTax::implementation
{
    // How to use SeenTax: a card for each gesture with a practice area that reacts to the mouse input the gesture
    // makes, next to the camera view. Like the settings window it doesn't use the Engine's control pipe: the toolbar
    // (MainWindow) passes each Engine state on. The camera view has the preview pipe open while this window is.
    struct InstructionsWindow : InstructionsWindowT<InstructionsWindow>
    {
        InstructionsWindow() = default;

        // Named XAML elements only exist after the base InitializeComponent, so setup happens here.
        void InitializeComponent();

        // For the toolbar, on the UI thread.
        void ShowConnected(bool connected);
        void ApplySettings(seentax::EngineState const& state);
        void ShowStatus(seentax::EngineState const& state);
        void BringToFront();

    private:
        using Clock = std::chrono::steady_clock;
        using IInspectable = winrt::Windows::Foundation::IInspectable;
        using RoutedEventArgs = winrt::Microsoft::UI::Xaml::RoutedEventArgs;

        // How often each practice area saw its gesture, so every try after the first shows too.
        struct Tries
        {
            int move = 0;
            int leftClick = 0;
            int rightClick = 0;
            int doubleClick = 0;
            int drag = 0;
            int scroll = 0;
            int minimize = 0;
        };

        void SetUpWindow();
        void FillScrollList();
        void ListenToPractice();
        void ListenToDrag();
        void ListenToMinimizePractice();
        void ShowPoses(seentax::PoseBindings const& poses);
        void MoveSquare(double right, double down);
        void OnScrolled();
        // A window subclass procedure (SetWindowSubclass): it sees each of this window's messages first.
        static LRESULT CALLBACK WatchMessages(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR self);
        bool CatchMinimize();

        Tries m_tries;
        double m_dragFromLeft = 0;
        double m_dragFromTop = 0;
        Clock::time_point m_lastScroll{};
        HWND m_window = nullptr;
        bool m_catchMinimize = false;
    };
}

namespace winrt::SeenTax::factory_implementation
{
    struct InstructionsWindow : InstructionsWindowT<InstructionsWindow, implementation::InstructionsWindow>
    {
    };
}
