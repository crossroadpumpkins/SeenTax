#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <mutex>
#include <stop_token>
#include <thread>

#include <winrt/base.h>

#include "ControlMessages.h"
#include "ServerPipe.h"

namespace seentax
{
    // Serves the Control Panel's control connection on its own thread, one connection at a time.
    class ControlServer
    {
    public:
        using StateSource = std::function<EngineState()>;
        using RequestHandler = std::function<void(const EngineRequest&)>;

        ControlServer(ServerPipe pipe, StateSource state, RequestHandler onRequest, std::function<void()> onConnected);
        ControlServer(const ControlServer&) = delete;
        ControlServer& operator=(const ControlServer&) = delete;

        void StateChanged();

        // Asks the Control Panel to open one of its windows (the tray menu's Settings and How to use SeenTax): at
        // once if one is connected, otherwise in the first message to the next one, if it connects within
        // kOpenRequestLifetime (ControlServer.cpp). False when no Control Panel is connected or on its way (an
        // earlier request still waiting for one): then the caller starts one. Call it right after the menu click,
        // while the Engine may still bring a window to the front.
        bool Open(PanelWindow window);

        // After the Control Panel couldn't be started, so that the next request starts it again.
        void DropOpenRequest();

    private:
        void Run(std::stop_token stop);
        void ServeClient();
        bool WaitForMessage(ServerPipe::Read& read, std::uint64_t seq);
        bool SendState(std::uint64_t seq);
        PanelWindow TakeOpenRequest();

        ServerPipe m_pipe;
        StateSource m_state;
        RequestHandler m_onRequest;
        std::function<void()> m_onConnected;
        winrt::handle m_stateChanged;
        std::atomic<bool> m_connected{ false };
        std::atomic<DWORD> m_clientProcess{ 0 };
        std::mutex m_openMutex;
        PanelWindow m_openRequest = PanelWindow::None;
        std::chrono::steady_clock::time_point m_openRequestedAt;
        std::jthread m_thread; // last, so it stops before the pipe goes away
    };

    // Starts the Control Panel the way its Start menu entry does. The Engine runs inside the same package (the
    // Control Panel starts it from the package folder), so the package's own app list has it; an Engine that
    // Visual Studio started has no package and can't. Calls `onFailed` on some thread if it didn't start.
    void StartControlPanel(std::function<void()> onFailed);
}
