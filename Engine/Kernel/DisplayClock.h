#pragma once

#include <winrt/base.h>

#include "Timing.h"

namespace seentax
{
    // Compositor clock where Windows has one, else a high-resolution timer; one thread only.
    class DisplayClock
    {
    public:
        explicit DisplayClock(int refreshRateHz);

        Clock::time_point WaitForNextFrame();

        // After waiting on something else: the next frame counts from now.
        void Restart() { m_lastTick = Clock::now(); }

    private:
        winrt::handle m_timer;
        Clock::duration m_period;
        Clock::time_point m_lastTick = Clock::now();
        bool m_loggedClock = false;
        bool m_loggedTimer = false;
    };
}
