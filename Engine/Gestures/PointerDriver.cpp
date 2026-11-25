#include "PointerDriver.h"

#include <chrono>
#include <exception>
#include <format>
#include <string>

#include "Kernel/Cursor.h"
#include "Kernel/DisplayClock.h"
#include "Log.h"
#include "Timing.h"

namespace seentax
{
    namespace
    {
        constexpr auto kIdleWait = std::chrono::milliseconds(500);
    }

    PointerDriver::PointerDriver(CommandExecutor& executor)
        : m_executor(executor), m_refreshRateHz(MainDisplayRefreshRate()), m_thread([this](std::stop_token stop) { Run(stop); })
    {
    }

    void PointerDriver::Run(std::stop_token stop)
    {
        try
        {
            DisplayClock clock(m_refreshRateHz);
            while (!stop.stop_requested())
            {
                if (const auto gestures = m_gestures.Take())
                {
                    m_controller.SetGestures(*gestures);
                }
                std::optional<PointerSample> sample;
                if (m_controller.Active())
                {
                    clock.WaitForNextFrame();
                    sample = m_samples.Take();
                    ++m_updates;
                }
                else
                {
                    // Nothing to move: wait for the tracker instead of ticking idly.
                    sample = m_samples.WaitAndTake(stop, kIdleWait);
                    clock.Restart();
                }
                const bool moved = Execute(m_controller.Update(sample, Clock::now()));
                if (m_controller.FollowsMovingHand())
                {
                    ++m_movingUpdates;
                    m_stalledUpdates += moved ? 0 : 1;
                }
            }
        }
        catch (const std::exception& error)
        {
            Log("Error in the cursor thread: {}", error.what());
        }
        m_executor.ReleaseButtons(); // never leave the button down
    }

    bool PointerDriver::Execute(const PointerCommand& command)
    {
        // Logged first: the executor's own log lines (a window it couldn't close, ...) then follow the gesture's.
        if (command.event != GestureEvent::None)
        {
            Report(command);
        }
        return m_executor.Execute(command.Input());
    }

    void PointerDriver::Report(const PointerCommand& command)
    {
        m_events.Put(command.event);
        const bool dryRun = m_executor.DryRun();
        std::string line = std::format("         -> {}", Describe(command.event));
        if (command.moveTo && command.button != ButtonAction::None)
        {
            const auto pixel = ToDesktopPixels(*command.moveTo, m_executor.Desktop());
            line += std::format(" at ({:.0f}, {:.0f}){}", pixel.x, pixel.y, dryRun ? " (dry run: not sent)" : "");
        }
        else if (command.system != SystemAction::None && dryRun)
        {
            line += " (dry run: not sent)";
        }
        Log("{}", line);
    }
}
