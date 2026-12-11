#include "pch.h"
#include "MainWindow.xaml.h"
#if __has_include("MainWindow.g.cpp")
#include "MainWindow.g.cpp"
#endif

#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string_view>
#include <utility>

#include <winrt/Microsoft.UI.Windowing.h>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Graphics.h>

#include "Applying.h"
#include "WindowPlacement.h"

using namespace winrt;
using namespace Microsoft::UI::Windowing;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;

namespace
{
    using seentax::Change;
    using seentax::Settings;

    // In DIPs (1/96 inch). The width is a first guess, used until the toolbar has loaded and can be measured.
    constexpr double kEstimatedToolbarWidth = 302;
    constexpr double kToolbarHeight = 48; // the Toolbar grid's height in MainWindow.xaml
    constexpr double kScreenTopMargin = 12; // as far below the top of the screen as Snipping Tool's capture bar
}

namespace winrt::SeenTax::implementation
{
    void MainWindow::InitializeComponent()
    {
        MainWindowT::InitializeComponent();
        SetUpToolbarWindow();
        ListenToControls();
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
            m_toolbarWidth = MeasureToolbarWidth();
            FitWindowToContent();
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
        // Click, not Checked: only the user raises it, so applying the Engine's state doesn't send it back.
        PrecisionButton().Click([this](IInspectable const&, RoutedEventArgs const&) {
            Send(Change<&Settings::precisionMode>(unbox_value_or<bool>(PrecisionButton().IsChecked(), false)));
        });
        SettingsButton().Click([this](IInspectable const&, RoutedEventArgs const&) { OpenSettings(); });
        InstructionsButton().Click([this](IInspectable const&, RoutedEventArgs const&) { OpenInstructions(); });
        CloseButton().Click([this](IInspectable const&, RoutedEventArgs const&) { Close(); });
        // The toolbar is the app: closing it closes the other windows too.
        Closed([this](IInspectable const&, WindowEventArgs const&) {
            CloseSettings();
            CloseInstructions();
        });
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

    // The Engine's tray menu asks for these. Each request comes in one message only, whatever its seq.
    void MainWindow::OpenRequested(seentax::PanelWindow window)
    {
        switch (window)
        {
        case seentax::PanelWindow::Settings:
            OpenSettings();
            break;
        case seentax::PanelWindow::Instructions:
            OpenInstructions();
            break;
        case seentax::PanelWindow::None:
            break;
        }
    }

    void MainWindow::ShowConnected(bool connected)
    {
        EngineControls().Opacity(connected ? 1.0 : 0.0);
        EngineControls().IsHitTestVisible(connected);
        EngineMissingText().Visibility(connected ? Visibility::Collapsed : Visibility::Visible);
        TrackingSelector().IsEnabled(connected);
        PrecisionButton().IsEnabled(connected);
        if (!connected)
        {
            EnableWindowButtons(false); // no Engine, no hand tracking; once connected, ApplySettings says
        }
        if (m_settings)
        {
            m_settings->ShowConnected(connected);
        }
        if (m_instructions)
        {
            m_instructions->ShowConnected(connected);
        }
    }

    // Settings and How to use SeenTax open only while hand tracking is on, as the Engine reports it, not as the
    // switch shows a change still on its way. A window that is open already stays usable.
    void MainWindow::EnableWindowButtons(bool trackingOn)
    {
        SettingsButton().IsEnabled(trackingOn);
        InstructionsButton().IsEnabled(trackingOn);
    }

    void MainWindow::ApplySettings(seentax::EngineState const& state)
    {
        const seentax::Applying applying(m_applying);
        ShowTracking(state.settings.trackingOn);
        EnableWindowButtons(state.settings.trackingOn);
        PrecisionButton().IsChecked(state.settings.precisionMode);
        if (m_settings)
        {
            m_settings->ApplySettings(state);
        }
        if (m_instructions)
        {
            m_instructions->ApplySettings(state);
        }
    }

    void MainWindow::ShowStatus(seentax::EngineState const& state)
    {
        if (m_settings)
        {
            m_settings->ShowStatus(state);
        }
        if (m_instructions)
        {
            m_instructions->ShowStatus(state);
        }
    }

    // One settings window at a time: the button brings an open one to the front.
    void MainWindow::OpenSettings()
    {
        if (!m_settings)
        {
            // make_self, not make: it returns the C++ class, whose methods for the toolbar aren't in the IDL.
            m_settings = make_self<SettingsWindow>();
            // Weak references back to the toolbar, which already holds the window: a strong one each way
            // would keep both alive forever.
            m_settings->SendRequestsTo([weak = get_weak()](seentax::EngineRequest request) {
                if (const auto self = weak.get())
                {
                    self->Send(std::move(request));
                }
            });
            m_settings->Closed([weak = get_weak()](IInspectable const&, WindowEventArgs const&) {
                if (const auto self = weak.get())
                {
                    self->m_settings = nullptr;
                }
            });

            m_settings->ShowConnected(m_state.has_value());
            if (m_state)
            {
                m_settings->ApplySettings(*m_state);
                m_settings->ShowStatus(*m_state);
            }
        }
        m_settings->BringToFront();
    }

    void MainWindow::CloseSettings()
    {
        if (const auto settings = std::exchange(m_settings, nullptr))
        {
            settings->Close();
        }
    }

    void MainWindow::OpenInstructions()
    {
        if (!m_instructions)
        {
            m_instructions = make_self<InstructionsWindow>();
            m_instructions->Closed([weak = get_weak()](IInspectable const&, WindowEventArgs const&) {
                if (const auto self = weak.get())
                {
                    self->m_instructions = nullptr;
                }
            });
            m_instructions->ShowConnected(m_state.has_value());
            if (m_state)
            {
                m_instructions->ApplySettings(*m_state);
                m_instructions->ShowStatus(*m_state);
            }
        }
        m_instructions->BringToFront();
    }

    void MainWindow::CloseInstructions()
    {
        if (const auto instructions = std::exchange(m_instructions, nullptr))
        {
            instructions->Close();
        }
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
