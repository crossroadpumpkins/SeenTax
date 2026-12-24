#pragma once

#include <chrono>
#include <thread>

#include "WindowsHeaders.h"

namespace seentax
{
    // The hook runs on its own thread because Windows waits for it on every mouse event.
    class HandOnlyMode
    {
    public:
        static constexpr std::chrono::milliseconds kHold{ 300 };

        HandOnlyMode();
        ~HandOnlyMode();
        HandOnlyMode(const HandOnlyMode&) = delete;
        HandOnlyMode& operator=(const HandOnlyMode&) = delete;

        // Both from any thread.
        void HandFollowed();
        void Release();

    private:
        void Run();

        DWORD m_threadId = 0;
        std::jthread m_thread; // last, so it stops before the members it uses go
    };
}
