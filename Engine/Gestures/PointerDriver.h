#pragma once

#include <atomic>
#include <optional>
#include <stop_token>
#include <thread>

#include "Kernel/CommandExecutor.h"
#include "LatestValue.h"
#include "PointerController.h"

namespace seentax
{
    // Runs PointerController on its own thread, once per display refresh (the kernel's DisplayClock), and
    // hands each decision to the kernel's CommandExecutor. Sleeps while there's no hand to follow.
    class PointerDriver
    {
    public:
        // The executor must outlive the driver.
        explicit PointerDriver(CommandExecutor& executor);

        // Called by the tracking thread for every camera frame.
        void Publish(const PointerSample& sample) { m_samples.Put(sample); }

        void SetGestures(const GestureMap& gestures) { m_gestures.Put(gestures); }

        // The newest gesture decided since the last call, for the preview.
        std::optional<GestureEvent> TakeEvent() { return m_events.Take(); }

        int RefreshRateHz() const { return m_refreshRateHz; }

        // Counts since the last call, for the status line.
        struct Updates
        {
            int updates = 0;
            int movingUpdates = 0;
            int stalledUpdates = 0;
        };
        Updates TakeUpdates() { return { m_updates.exchange(0), m_movingUpdates.exchange(0), m_stalledUpdates.exchange(0) }; }

    private:
        void Run(std::stop_token stop);
        bool Execute(const PointerCommand& command);
        void Report(const PointerCommand& command);

        CommandExecutor& m_executor;
        const int m_refreshRateHz;
        LatestValue<PointerSample> m_samples;
        LatestValue<GestureMap> m_gestures;
        LatestValue<GestureEvent> m_events;
        PointerController m_controller; // driver thread only
        std::atomic<int> m_updates{ 0 };
        std::atomic<int> m_movingUpdates{ 0 };
        std::atomic<int> m_stalledUpdates{ 0 };
        std::jthread m_thread; // last: it starts in the constructor and uses everything above
    };
}
