#pragma once

#include <chrono>
#include <optional>

#include "ImagePreprocessing.h"

namespace seentax
{
    // Precision mode: slow movements are held back, so a resting hand doesn't shake the pointer and small
    // targets are easier to hit. Faster movement then catches the held-back distance up.
    class PrecisionPointer
    {
    public:
        using Time = std::chrono::steady_clock::time_point;

        static constexpr float kPreciseBelow = 0.2f;
        static constexpr float kCatchUpDistance = 0.1f;

        Point2 Update(Point2 target, Time time);
        void Pause() { m_last.reset(); }
        void Reset() { *this = PrecisionPointer{}; }

    private:
        struct Step
        {
            Point2 target;
            Time time;
        };

        std::optional<Step> m_last;
        Point2 m_offset;
    };
}
