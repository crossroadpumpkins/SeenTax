#pragma once

#include <chrono>
#include <deque>

#include "ImagePreprocessing.h"

namespace seentax
{
    // The hand's real speed, from raw positions: the 1€ filter's own estimate reads high while it lags.
    class HandMotion
    {
    public:
        using Time = std::chrono::steady_clock::time_point;

        // Long enough to average out landmark jitter, short enough to reach zero soon after a stop.
        static constexpr std::chrono::milliseconds kWindow{ 150 };

        void Update(Point2 position, Time time);
        Point2 Velocity() const { return m_velocity; } // per second, in the positions' units
        void Reset() { *this = HandMotion{}; }

    private:
        struct Sample
        {
            Point2 position;
            Time time;
        };

        Point2 Slope() const;

        std::deque<Sample> m_recent;
        Point2 m_velocity;
    };
}
