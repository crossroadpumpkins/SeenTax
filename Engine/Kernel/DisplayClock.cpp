#include "DisplayClock.h"

#include <algorithm>
#include <chrono>
#include <ratio>
#include <stdexcept>

#include "Log.h"
#include "WindowsHeaders.h"

#include <dcomp.h> // only for DCompositionWaitForCompositorClock's type: FindCompositorClock looks it up

namespace seentax
{
    namespace
    {
        constexpr DWORD kCompositorWaitMs = 100;
        constexpr auto kShortestTick = std::chrono::milliseconds(2);

        using WaitForCompositorClock = decltype(&DCompositionWaitForCompositorClock);

        // Windows 11 added the compositor clock. Linking to it would keep Windows 10 from starting the Engine at all
        // ("The ordinal 1104 could not be located"), so it's looked up once at run time; without it, the timer in
        // NextTick sets the pace. dcomp.dll then stays loaded for the rest of the run.
        WaitForCompositorClock FindCompositorClock()
        {
            static const WaitForCompositorClock wait = [] {
                const HMODULE dcomp = LoadLibraryExW(L"dcomp.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
                return dcomp ? reinterpret_cast<WaitForCompositorClock>(GetProcAddress(dcomp, "DCompositionWaitForCompositorClock"))
                             : nullptr;
            }();
            return wait;
        }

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
            const WaitForCompositorClock waitForCompositor = FindCompositorClock();
            const DWORD status = waitForCompositor ? waitForCompositor(0, nullptr, kCompositorWaitMs) : ERROR_PROC_NOT_FOUND;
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
        if (!FindCompositorClock())
        {
            m_loggedTimer = true; // said here, more plainly than the status line in WaitForNextFrame would
            Log("Cursor updates follow a timer: this Windows has no compositor clock (Windows 11 added it)");
        }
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
