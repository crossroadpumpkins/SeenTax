#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "HandLandmarks.h"
#include "ImagePreprocessing.h"
#include "PalmDetection.h"

namespace seentax
{
    enum class HandDistance : std::uint8_t
    {
        Unknown,
        TooFar,
        Good,
        TooClose,
    };

    inline constexpr float kTooFarBelow = 0.30f;
    inline constexpr float kTooCloseAbove = 0.90f;

    constexpr HandDistance DistanceOf(float squareInPictureHeights)
    {
        if (!(squareInPictureHeights > 0.0f))
        {
            return HandDistance::Unknown;
        }
        if (squareInPictureHeights < kTooFarBelow)
        {
            return HandDistance::TooFar;
        }
        return squareInPictureHeights > kTooCloseAbove ? HandDistance::TooClose : HandDistance::Good;
    }

    constexpr std::string_view Describe(HandDistance distance)
    {
        switch (distance)
        {
        case HandDistance::TooFar:
            return "too far";
        case HandDistance::Good:
            return "good distance";
        case HandDistance::TooClose:
            return "too close";
        case HandDistance::Unknown:
            break;
        }
        return "";
    }

    constexpr bool WrongDistance(HandDistance distance)
    {
        return distance == HandDistance::TooFar || distance == HandDistance::TooClose;
    }

    // The distance hint: the followed hand's square as a share of the picture height, smoothed over
    // kSmoothing so a single odd frame doesn't flip it.
    class HandDistanceMeter
    {
    public:
        using Time = std::chrono::steady_clock::time_point;

        static constexpr std::chrono::milliseconds kSmoothing{ 500 };

        // Nullopt while no hand is followed: the next hand starts from its own size.
        void Update(std::optional<float> squareInPictureHeights, Time at);

        float Square() const { return m_square.value_or(0.0f); } // 0 without a hand
        HandDistance Distance() const { return DistanceOf(Square()); }

    private:
        std::optional<float> m_square;
        Time m_at{};
    };

    // Where the landmark model looks: a square around the whole hand, turned so the hand is upright.

    // From a palm detection: the first frame, or after the hand was lost.
    SquareRegion HandRegionFromPalm(const PalmDetection& palm);

    // From this frame's landmarks, for the next frame.
    SquareRegion HandRegionFromLandmarks(std::span<const Point2, kLandmarkCount> landmarks);
}
