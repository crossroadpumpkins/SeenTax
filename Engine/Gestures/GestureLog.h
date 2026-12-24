#pragma once

#include <optional>
#include <string_view>

#include "Fist.h"
#include "Pinch.h"
#include "Timing.h"

namespace seentax
{
    class GestureLog
    {
    public:
        void Pinch(const PinchDetector& detector, Clock::time_point at);
        void Fist(const FistDetector& detector, Clock::time_point at);
        void End(Clock::time_point at, std::string_view why);

    private:
        struct PinchInProgress
        {
            Clock::time_point started;
            float lowestRatio = 0.0f;
        };

        struct NearMiss
        {
            float lowestRatio = 0.0f;
            PinchBlocker blocker = PinchBlocker::None;
        };

        void NotePinch(const PinchDetector& detector, Clock::time_point at);
        void NoteNearMiss(const PinchDetector& detector);
        void EndPinch(Clock::time_point at, std::string_view how);
        void EndFist(Clock::time_point at, std::string_view how);

        std::optional<PinchInProgress> m_pinch;
        std::optional<NearMiss> m_nearMiss;
        bool m_nearMissArmed = true;
        std::optional<Clock::time_point> m_fistClosedAt;
        float m_lowestFistRatio = 0.0f;
    };
}
