#pragma once

#include <chrono>
#include <thread>

#include "WindowsHeaders.h"

namespace seentax
{
    // Keeps the real mouse and trackpad off the cursor while the hand drives it: a low-level mouse hook drops their
    // moves, clicks and wheel turns (which ones: RealMouseFilter in Shared\RealMouseFilter.h). SeenTax's own input
    // gets through, because Windows marks everything SendInput sends as injected.
    //
    // The hook has a thread of its own: Windows waits for the hook on every mouse event, so a busy thread would make
    // the whole mouse lag. The hook is there only while blocking, and blocking lasts kHold past the last
    // HandFollowed: if the camera or the tracking thread stops, the real mouse comes back by itself.
    class RealMouseBlocker
    {
    public:
        static constexpr std::chrono::milliseconds kHold{ 300 };

        RealMouseBlocker();
        ~RealMouseBlocker();
        RealMouseBlocker(const RealMouseBlocker&) = delete;
        RealMouseBlocker& operator=(const RealMouseBlocker&) = delete;

        // Any thread: a camera frame found the followed hand.
        void HandFollowed();
        // Any thread: the real mouse and trackpad work again at once.
        void Release();

    private:
        void Run();

        DWORD m_threadId = 0;
        std::jthread m_thread; // last, so it stops before the members it uses go
    };
}
