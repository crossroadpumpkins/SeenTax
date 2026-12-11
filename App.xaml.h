#pragma once

#include "App.xaml.g.h"

#include <winrt/Microsoft.Windows.AppLifecycle.h>

namespace winrt::SeenTax::implementation
{
    struct App : AppT<App>
    {
        App();

        void OnLaunched(Microsoft::UI::Xaml::LaunchActivatedEventArgs const&);

    private:
        winrt::fire_and_forget HandOver(winrt::Microsoft::Windows::AppLifecycle::AppInstance first);

        winrt::Microsoft::UI::Xaml::Window window{ nullptr };
    };
}
