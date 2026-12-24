#pragma once

#include <optional>

#include "ImagePreprocessing.h"

namespace seentax
{
    // The model's points shake a few pixels on a resting hand, and at 200% speed that shake shows on screen.
    class SlowMoveFilter
    {
    public:
        static constexpr float kSlowBelow = 0.05f; // screen widths per second; at 0.2 small aiming moves lost about 60% of their distance
        static constexpr float kCatchUpDistance = 0.1f;

        // handSpeed comes from HandMotion because the smoothed target's own speed trails the hand's.
        Point2 Update(Point2 target, float handSpeed);
        void Pause() { m_lastTarget.reset(); }
        void Reset() { *this = SlowMoveFilter{}; }

    private:
        std::optional<Point2> m_lastTarget;
        Point2 m_lag;
    };
}
