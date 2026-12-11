#pragma once

#include <atomic>
#include <chrono>
#include <optional>
#include <stop_token>
#include <thread>

#include "Kernel/CommandExecutor.h"
#include "Kernel/ScreenHints.h"
#include "LatestValue.h"
#include "PointerController.h"

namespace seentax
{
    // Runs PointerController on its own thread, once per display refresh (the kernel's DisplayClock), and
    // hands each decision to the kernel's CommandExecutor, and its name to the label next to the pointer
    // (ScreenHints). Sleeps while there's no hand to follow.
    class PointerDriver
    {
    public:
        static constexpr std::chrono::milliseconds kClickLabelTime{ 700 };

        // The executor and the hints must outlive the driver.
        PointerDriver(CommandExecutor& executor, ScreenHints& hints);

        // Called by the tracking thread for every camera frame.
        void Publish(const PointerSample& sample) { m_samples.Put(sample); }

        void SetGestures(const GestureMap& gestures) { m_gestures.Put(gestures); }

        // The newest gesture decided since the last call, for the preview.
        std::optional<GestureEvent> TakeEvent() { return m_events.Take(); }

        int RefreshRateHz() const { return m_refreshRateHz; }

        // The cursor stays put during a scroll while the hand moves up and down; any thread may ask.
        bool Scrolling() const { return m_ongoing == OngoingGesture::Scrolling; }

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
        void ShowLabel(GestureEvent event);

        CommandExecutor& m_executor;
        ScreenHints& m_hints;
        const int m_refreshRateHz;
        LatestValue<PointerSample> m_samples;
        LatestValue<GestureMap> m_gestures;
        LatestValue<GestureEvent> m_events;
        PointerController m_controller; // driver thread only
        std::atomic<OngoingGesture> m_ongoing{ OngoingGesture::None };
        std::atomic<int> m_updates{ 0 };
        std::atomic<int> m_movingUpdates{ 0 };
        std::atomic<int> m_stalledUpdates{ 0 };
        std::jthread m_thread; // last: it starts in the constructor and uses everything above
    };
}
