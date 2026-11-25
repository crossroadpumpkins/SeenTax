#include "DisplayClock.h"

#include <algorithm>
#include <chrono>
#include <ratio>
#include <stdexcept>

#include "Log.h"
#include "WindowsHeaders.h"

#include <dcomp.h>

#pragma comment(lib, "dcomp")

namespace seentax
{
    namespace
    {
        constexpr DWORD kCompositorWaitMs = 100;
        constexpr auto kShortestTick = std::chrono::milliseconds(2);

        struct Tick
        {
            Clock::time_point at;
            DWORD compositorStatus = 0;
        };

        winrt::handle CreateHighResolutionTimer()
        {
            winrt::handle timer{ CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS) };
            if (!timer)
            {
                throw std::runtime_error("Couldn't create a high-resolution timer");
            }
            return timer;
        }

        void SleepUntil(const winrt::handle& timer, Clock::time_point wakeAt)
        {
            const auto wait = wakeAt - Clock::now();
            if (wait <= Clock::duration::zero())
            {
                return;
            }
            LARGE_INTEGER dueTime{};
            // Negative means relative to now, in 100 ns units.
            dueTime.QuadPart = -std::chrono::duration_cast<std::chrono::duration<long long, std::ratio<1, 10'000'000>>>(wait).count();
            SetWaitableTimer(timer.get(), &dueTime, 0, nullptr, nullptr, FALSE);
            WaitForSingleObject(timer.get(), INFINITE);
        }

        Tick NextTick(const winrt::handle& timer, Clock::time_point lastTick, Clock::duration period)
        {
            const DWORD status = DCompositionWaitForCompositorClock(0, nullptr, kCompositorWaitMs);
            const auto now = Clock::now();
            if (status == 0 && now - lastTick >= kShortestTick)
            {
                return { now, status };
            }
            const auto next = std::max(lastTick + period, now);
            SleepUntil(timer, next);
            return { next, status == 0 ? static_cast<DWORD>(WAIT_TIMEOUT) : status };
        }
    }

    DisplayClock::DisplayClock(int refreshRateHz)
        : m_timer(CreateHighResolutionTimer()),
          m_period(std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(1.0 / refreshRateHz)))
    {
    }

    Clock::time_point DisplayClock::WaitForNextFrame()
    {
        const auto tick = NextTick(m_timer, m_lastTick, m_period);
        if (tick.compositorStatus == 0 && !m_loggedClock)
        {
            m_loggedClock = true;
            Log("Cursor updates follow the screen's refresh (compositor clock)");
        }
        else if (tick.compositorStatus != 0 && !m_loggedTimer)
        {
            m_loggedTimer = true;
            Log("Cursor updates fell back to a timer (compositor clock status 0x{:08X})", tick.compositorStatus);
        }
        m_lastTick = tick.at;
        return tick.at;
    }
}
