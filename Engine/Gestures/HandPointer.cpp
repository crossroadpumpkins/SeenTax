#include "HandPointer.h"

#include <cmath>
#include <utility>

#include "Kernel/HandLandmarkModel.h"

namespace seentax
{
    namespace
    {
        // Steady for a hand that shakes (a tremor: 4-6 Hz with Parkinson's disease, up to 12 Hz in others): once
        // Precision mode, now always on. Shaking is speed, and speed opens the 1€ filter, so the old velocityCutoffHz
        // of 1 Hz passed a strong tremor on to the pointer. Judging the speed over a longer time (velocityCutoffHz) keeps a shake of 4 Hz or more from
        // counting as speed, while a real move still opens the filter, a little later. Simulated at 30 fps, a 5 Hz
        // shake of +-38 px leaves +-1.6 px on the pointer instead of +-5.1, for about 10 ms more lag.
        constexpr OneEuroSettings kSteadySmoothing{ .minCutoffHz = 0.3f, .beta = 10.0f, .velocityCutoffHz = 0.3f };

        constexpr float kStillSpeed = 0.0175f; // camera picture widths per second, like PointerController's speed limits
    }

    PointerSettings PointerSettingsFor(const Settings& settings, Point2 center)
    {
        return { ActiveAreaFor(center), UsesPinch(settings.poses), UsesFist(settings.poses) };
    }

    HandPointer::HandPointer(DesktopSize desktop)
        : m_desktop(desktop), m_filter(kSteadySmoothing)
    {
    }

    PointerSample HandPointer::Update(const TrackedFrame& tracked, const CameraFrame& frame, const PointerSettings& settings)
    {
        if (!tracked.handFound)
        {
            return Lose(frame.capturedAt, "hand lost");
        }
        if (m_area != settings.area)
        {
            m_filter.Reset();
            m_motion.Reset();
            m_slowMoves.Reset();
            m_last.reset();
            m_area = settings.area;
        }

        const auto anchor = PointerAnchor(tracked.landmarks);
        const auto target = ImageToScreenFraction(anchor, frame.width, frame.height, settings.area, true);
        // Unclamped, so a hand pushing on past a screen edge still brings the pointer to it.
        const auto smoothed = m_filter.Filter(ImageToAreaFraction(anchor, frame.width, frame.height, settings.area, true), frame.capturedAt);
        m_motion.Update(target, frame.capturedAt);
        const auto velocity = m_motion.Velocity();
        const auto pointer = m_slowMoves.Update(smoothed, std::hypot(velocity.x, velocity.y));
        PointerSample sample{ frame.capturedAt, true, pointer, smoothed, velocity };
        sample.activeAreaSize = settings.area.right - settings.area.left;
        MeasureJitter(target, smoothed, pointer, std::hypot(sample.velocity.x, sample.velocity.y) * sample.activeAreaSize);
        const auto& points = tracked.model->landmarks;
        const float toCameraPixels = tracked.handRegion->size / HandLandmarkModel::kInputSize;
        const float handSize = HandSize(points) * toCameraPixels;
        sample.pinched = m_pinch.Update(FingerGap(points) * toCameraPixels, handSize, tracked.model->handPresence, frame.capturedAt);
        sample.pinchRatio = m_pinch.Ratio();
        if (settings.pinchUsed)
        {
            m_log.Pinch(m_pinch, frame.capturedAt);
        }
        sample.fist = m_fist.Update(FistRatio(points), tracked.model->handPresence, frame.capturedAt);
        sample.nearlyFist = m_fist.NearlyClosed();
        if (settings.fistUsed)
        {
            m_log.Fist(m_fist, frame.capturedAt);
        }
        return sample;
    }

    PointerSample HandPointer::Lose(Clock::time_point at, std::string_view why)
    {
        m_log.End(at, why);
        m_pinch.Reset();
        m_fist.Reset();
        m_filter.Reset();
        m_motion.Reset();
        m_slowMoves.Pause();
        m_last.reset();
        return { .capturedAt = at };
    }

    std::optional<HandPointer::Jitter> HandPointer::TakeJitter()
    {
        const int frames = std::exchange(m_stillFrames, 0);
        const double rawSquares = std::exchange(m_rawSquares, 0.0);
        const double smoothedSquares = std::exchange(m_smoothedSquares, 0.0);
        const double pointerSquares = std::exchange(m_pointerSquares, 0.0);
        if (frames == 0)
        {
            return std::nullopt;
        }
        return Jitter{ std::sqrt(rawSquares / frames), std::sqrt(smoothedSquares / frames), std::sqrt(pointerSquares / frames) };
    }

    void HandPointer::MeasureJitter(Point2 raw, Point2 smoothed, Point2 pointer, float handSpeed)
    {
        if (m_last && handSpeed < kStillSpeed)
        {
            m_rawSquares += SquaredPixelDistance(m_last->raw, raw);
            m_smoothedSquares += SquaredPixelDistance(m_last->smoothed, smoothed);
            m_pointerSquares += SquaredPixelDistance(m_last->pointer, pointer);
            ++m_stillFrames;
        }
        m_last = Positions{ raw, smoothed, pointer };
    }

    double HandPointer::SquaredPixelDistance(Point2 a, Point2 b) const
    {
        const auto pixelA = ToDesktopPixels(a, m_desktop);
        const auto pixelB = ToDesktopPixels(b, m_desktop);
        const double dx = pixelA.x - pixelB.x;
        const double dy = pixelA.y - pixelB.y;
        return dx * dx + dy * dy;
    }
}
