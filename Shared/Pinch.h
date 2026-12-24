#pragma once

#include <chrono>
#include <optional>
#include <string_view>

#include "HandLandmarks.h"
#include "RecentRatios.h"

namespace seentax
{
    float FingerGap(const HandLandmarks& landmarks);

    float HandSize(const HandLandmarks& landmarks);

    // FingerGap / HandSize: about 0.15 touching, 0.4 and up apart.
    float PinchRatio(const HandLandmarks& landmarks);

    enum class PinchBlocker
    {
        None,
        UnsureTracking,
        ClosedTooSlowly,
    };

    constexpr std::string_view Describe(PinchBlocker blocker)
    {
        switch (blocker)
        {
        case PinchBlocker::UnsureTracking:
            return "unsure it sees a hand";
        case PinchBlocker::ClosedTooSlowly:
            return "fingers closed too slowly";
        case PinchBlocker::None:
            break;
        }
        return "";
    }

    // Median of three frames over a half-second hand size: one bad frame can't flip a pinch.
    class PinchDetector
    {
    public:
        static constexpr float kPressBelow = 0.36f;
        static constexpr float kReleaseAbove = 0.46f;
        static constexpr float kReleaseRise = 0.12f;    // opening this far above the pinch's lowest ratio also ends it
        static constexpr int kFramesToRelease = 2;
        static constexpr float kMinClosingDrop = 0.10f; // the fall needed within kClosingTime to start a pinch
        static constexpr std::chrono::milliseconds kClosingTime{ 400 };
        static constexpr float kMinPresence = 0.8f; // as in the model's reference code (OpenCV Model Zoo)
        static constexpr std::chrono::milliseconds kHandSizeTimeConstant{ 500 };

        bool Update(float fingerGap, float handSize, float handPresence, std::chrono::steady_clock::time_point time);

        bool Pinched() const { return m_pinched; }
        float Ratio() const { return m_ratio; }
        // The ratio that flips the state: below it a pinch starts, above it a pinch ends.
        float Threshold() const;
        PinchBlocker Blocker() const { return m_blocker; }

        void Reset();

    private:
        using Time = std::chrono::steady_clock::time_point;

        float SmoothHandSize(float handSize, Time time);

        bool m_pinched = false;
        float m_ratio = 0.0f;
        float m_lowestWhilePinched = 0.0f;
        int m_framesOpen = 0;
        PinchBlocker m_blocker = PinchBlocker::None;
        std::optional<float> m_handSize;
        std::optional<Time> m_lastTime;
        RecentRatios m_ratios{ kClosingTime };
    };
}
