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
    class ControlServer
    {
    public:
        using StateSource = std::function<EngineState()>;
        using RequestHandler = std::function<void(const EngineRequest&)>;

        ControlServer(ServerPipe pipe, StateSource state, RequestHandler onRequest, std::function<void()> onConnected);
        ControlServer(const ControlServer&) = delete;
        ControlServer& operator=(const ControlServer&) = delete;

        void StateChanged();

        // False if none is connected or coming: the caller must start one.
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

    // Not for an Engine Visual Studio started (no package); `onFailed` may run on any thread.
    void StartControlPanel(std::function<void()> onFailed);
}
