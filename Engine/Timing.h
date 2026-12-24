#pragma once

#include <chrono>
#include <optional>

namespace seentax
{
    using Clock = std::chrono::steady_clock;

    inline double MillisecondsBetween(Clock::time_point start, Clock::time_point end)
    {
        return std::chrono::duration<double, std::milli>(end - start).count();
    }

    // For testing recovery: the camera or GPU fails on purpose while this is open.
    struct FailureWindow
    {
        static constexpr std::chrono::seconds kLength{ 10 };

        std::optional<Clock::time_point> start;

        bool Open() const
        {
            const auto now = Clock::now();
            return start && now >= *start && now - *start < kLength;
        }
    };

    template <typename Work>
    double MillisecondsOf(Work&& work)
    {
        const auto start = Clock::now();
        work();
        return MillisecondsBetween(start, Clock::now());
    }
}
