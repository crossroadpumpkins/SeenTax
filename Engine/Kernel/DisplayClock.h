#pragma once

#include <winrt/base.h>

#include "Timing.h"

namespace seentax
{
    // Wakes once per displayed frame: on the compositor clock (DCompositionWaitForCompositorClock) when
    // Windows has one (Windows 11), otherwise on a high-resolution timer at `refreshRateHz`. Use it on one thread.
    class DisplayClock
    {
    public:
        explicit DisplayClock(int refreshRateHz);

        // Blocks until the next displayed frame; returns when it began.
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
