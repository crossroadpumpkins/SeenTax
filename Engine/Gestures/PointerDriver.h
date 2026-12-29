#pragma once

#include <atomic>
#include <chrono>
#include <optional>
#include <stop_token>
#include <string>
#include <thread>

#include "Kernel/Executors/CommandExecutor.h"
#include "Kernel/ScreenHints.h"
#include "LatestValue.h"
#include "PointerController.h"

namespace seentax
{
    class PointerDriver
    {
    public:
        static constexpr std::chrono::milliseconds kClickLabelTime{ 700 };

        // The executor and the hints must outlive the driver.
        PointerDriver(CommandExecutor& executor, ScreenHints& hints);

        void Publish(const PointerSample& sample) { m_samples.Put(sample); }

        void SetGestures(const GestureMap& gestures) { m_gestures.Put(gestures); }

        std::optional<GestureEvent> TakeEvent() { return m_events.Take(); }

        // Set once the driver's thread has ended on an error, so nothing moves the cursor any more.
        std::optional<std::string> TakeFailure() { return m_failure.Take(); }

        OngoingGesture Ongoing() const { return m_ongoing; }

        int RefreshRateHz() const { return m_refreshRateHz; }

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
        void ShowLabel(GestureEvent event);

        CommandExecutor& m_executor;
        ScreenHints& m_hints;
        const int m_refreshRateHz;
        LatestValue<PointerSample> m_samples;
        LatestValue<GestureMap> m_gestures;
        LatestValue<GestureEvent> m_events;
        LatestValue<std::string> m_failure;
        PointerController m_controller; // driver thread only
        std::atomic<OngoingGesture> m_ongoing{ OngoingGesture::None };
        std::atomic<int> m_updates{ 0 };
        std::atomic<int> m_movingUpdates{ 0 };
        std::atomic<int> m_stalledUpdates{ 0 };
        std::jthread m_thread; // last: it starts in the constructor and uses everything above
    };
}
