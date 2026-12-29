#include "pch.h"
#include "App.xaml.h"
#include "MainWindow.xaml.h"

#include <winrt/Microsoft.Windows.AppLifecycle.h>

#include "WindowPlacement.h"

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::Windows::AppLifecycle;

namespace winrt::SeenTax::implementation
{
    App::App()
    {
#if defined _DEBUG && !defined DISABLE_XAML_GENERATED_BREAK_ON_UNHANDLED_EXCEPTION
        UnhandledException([](IInspectable const&, UnhandledExceptionEventArgs const& e)
        {
            if (IsDebuggerPresent())
            {
                auto errorMessage = e.Message();
                __debugbreak();
            }
        });
#endif
    }

    // One Control Panel at a time: a second launch (the Start menu, or a click on the Engine's notification)
    // hands its activation to the first and quits. The Engine's pipe takes one client, so a second toolbar
    // could only say "Engine not running".
    void App::OnLaunched([[maybe_unused]] LaunchActivatedEventArgs const& e)
    {
        const auto first = AppInstance::FindOrRegisterForKey(L"ControlPanel");
        if (!first.IsCurrent())
        {
            HandOver(first);
            return;
        }
        window = make<MainWindow>();
        window.Activate();
        // Raised on a thread pool thread, so the window is brought forward on its own thread.
        first.Activated([this, queue = window.DispatcherQueue()](IInspectable const&, AppActivationArguments const&) {
            queue.TryEnqueue([this] {
                seentax::RestoreIfMinimized(window.AppWindow());
                window.Activate();
            });
        });
    }

    fire_and_forget App::HandOver(AppInstance first)
    {
        // This process was just launched, so it may bring a window forward; it lends that to the first one.
        AllowSetForegroundWindow(first.ProcessId());
        // Awaited, not .get(): blocking the UI thread is an error in C++/WinRT.
        co_await first.RedirectActivationToAsync(AppInstance::GetCurrent().GetActivatedEventArgs());
        Exit();
    }
}
