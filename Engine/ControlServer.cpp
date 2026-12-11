#include "ControlServer.h"

#include <array>
#include <span>
#include <utility>

#include <winrt/Windows.ApplicationModel.Core.h>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>

#include "Log.h"

namespace seentax
{
    namespace
    {
        // Long enough for a Control Panel the Engine started to come up and connect, even on a slow first start.
        constexpr auto kOpenRequestLifetime = std::chrono::seconds(20);

        winrt::handle CreateAutoResetEvent()
        {
            winrt::handle event{ CreateEventW(nullptr, FALSE, FALSE, nullptr) };
            if (!event)
            {
                winrt::throw_last_error();
            }
            return event;
        }

        // Waits for the launch on a thread-pool thread, so the tray's thread goes on handling messages.
        winrt::fire_and_forget LaunchControlPanel(std::function<void()> onFailed)
        {
            try
            {
                const auto apps = winrt::Windows::ApplicationModel::Package::Current().GetAppListEntries();
                if (apps.Size() > 0)
                {
                    if (co_await apps.GetAt(0).LaunchAsync())
                    {
                        Log("Started the Control Panel");
                        co_return;
                    }
                }
                Log("Couldn't start the Control Panel: Windows didn't launch it");
            }
            catch (const winrt::hresult_error& error)
            {
                Log("Couldn't start the Control Panel: {}", winrt::to_string(error.message()));
            }
            onFailed();
        }
    }

    ControlServer::ControlServer(ServerPipe pipe, StateSource state, RequestHandler onRequest, std::function<void()> onConnected)
        : m_pipe(std::move(pipe)),
          m_state(std::move(state)),
          m_onRequest(std::move(onRequest)),
          m_onConnected(std::move(onConnected)),
          m_stateChanged(CreateAutoResetEvent()),
          m_thread([this](std::stop_token stop) { Run(stop); })
    {
    }

    void ControlServer::StateChanged()
    {
        SetEvent(m_stateChanged.get());
    }

    bool ControlServer::Open(PanelWindow window)
    {
        const auto now = std::chrono::steady_clock::now();
        bool onItsWay = false;
        {
            const std::scoped_lock lock(m_openMutex);
            onItsWay = m_openRequest != PanelWindow::None && now - m_openRequestedAt < kOpenRequestLifetime;
            m_openRequest = window;
            if (!onItsWay)
            {
                m_openRequestedAt = now; // another click doesn't make the wait for the same Control Panel longer
            }
        }
        const bool connected = m_connected;
        if (connected)
        {
            // Right after a click on its tray menu the Engine may bring a window to the front. This passes that on
            // to the Control Panel, whose window would otherwise only flash on the taskbar.
            AllowSetForegroundWindow(m_clientProcess);
        }
        StateChanged();
        return connected || onItsWay;
    }

    void ControlServer::DropOpenRequest()
    {
        const std::scoped_lock lock(m_openMutex);
        m_openRequest = PanelWindow::None;
    }

    PanelWindow ControlServer::TakeOpenRequest()
    {
        const std::scoped_lock lock(m_openMutex);
        const auto request = std::exchange(m_openRequest, PanelWindow::None);
        return std::chrono::steady_clock::now() - m_openRequestedAt < kOpenRequestLifetime ? request : PanelWindow::None;
    }

    void ControlServer::Run(std::stop_token stop)
    {
        m_pipe.ServeClients(stop, { "Control Panel connected", "Control Panel disconnected", "Stopped serving the Control Panel" }, [this] {
            m_clientProcess = m_pipe.ClientProcessId();
            m_connected = true;
            m_onConnected();
            ServeClient();
            m_connected = false;
        });
    }

    void ControlServer::ServeClient()
    {
        std::uint64_t seq = 0;
        ResetEvent(m_stateChanged.get());
        if (!SendState(seq))
        {
            return;
        }
        while (true)
        {
            ServerPipe::Read read(m_pipe, kMaxMessageBytes);
            if (!WaitForMessage(read, seq))
            {
                return;
            }
            const auto message = read.Finish();
            if (!message)
            {
                return;
            }
            if (const auto request = ParseEngineRequest(*message))
            {
                seq = request->seq;
                m_onRequest(*request);
            }
            else
            {
                Log("Ignored a message from the Control Panel: {}", *message);
            }
            if (!SendState(seq))
            {
                return;
            }
        }
    }

    bool ControlServer::WaitForMessage(ServerPipe::Read& read, std::uint64_t seq)
    {
        const std::array events{ read.Event(), m_stateChanged.get(), m_pipe.CancelEvent() };
        while (true)
        {
            const DWORD woke = WaitForMultipleObjects(static_cast<DWORD>(events.size()), events.data(), FALSE, INFINITE);
            if (woke == WAIT_OBJECT_0)
            {
                return true;
            }
            if (woke != WAIT_OBJECT_0 + 1 || !SendState(seq))
            {
                return false;
            }
        }
    }

    bool ControlServer::SendState(std::uint64_t seq)
    {
        auto state = m_state();
        state.seq = seq;
        state.open = TakeOpenRequest();
        if (state.open != PanelWindow::None)
        {
            Log("Asked the Control Panel to open {}", NameOf(state.open, kPanelWindowNames));
        }
        const auto json = ToJson(state);
        return m_pipe.Send(std::as_bytes(std::span(json)));
    }

    void StartControlPanel(std::function<void()> onFailed)
    {
        LaunchControlPanel(std::move(onFailed));
    }
}
