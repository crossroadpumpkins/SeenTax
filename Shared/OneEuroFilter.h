#pragma once

#include <chrono>
#include <optional>

#include "ImagePreprocessing.h"

namespace seentax
{
    // The 1€ filter (Casiez, Roussel and Vogel, CHI 2012).
    struct OneEuroSettings
    {
        float minCutoffHz = 1.0f;      // lower: steadier at rest, but laggier
        float beta = 0.01f;            // higher: less lag when moving fast
        float velocityCutoffHz = 1.0f; // smoothing of the speed estimate
    };

    class PointFilter
    {
    public:
        explicit PointFilter(OneEuroSettings settings);

        // The first value after a reset passes through unchanged.
        Point2 Filter(Point2 value, std::chrono::steady_clock::time_point time);

        void Reset() { m_lastTime.reset(); }

    private:
        OneEuroSettings m_settings;
        std::optional<std::chrono::steady_clock::time_point> m_lastTime;
        Point2 m_value;
        Point2 m_velocity;
    };
}
