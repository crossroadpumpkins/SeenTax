#pragma once

#include <optional>
#include <string_view>

#include "Kernel/Camera.h"
#include "Kernel/Executors/Cursor.h"
#include "CursorMapping.h"
#include "Fist.h"
#include "GestureLog.h"
#include "HandMotion.h"
#include "Kernel/HandTracker.h"
#include "ImagePreprocessing.h"
#include "SlowMoveFilter.h"
#include "OneEuroFilter.h"
#include "Pinch.h"
#include "PointerController.h"
#include "Settings.h"
#include "Timing.h"

namespace seentax
{
    struct PointerSettings
    {
        ActiveArea area = kDefaultActiveArea;
        bool pinchUsed = false;
        bool fistUsed = false;
    };

    PointerSettings PointerSettingsFor(const Settings& settings, Point2 center);

    class HandPointer
    {
    public:
        explicit HandPointer(DesktopSize desktop);

        PointerSample Update(const TrackedFrame& tracked, const CameraFrame& frame, const PointerSettings& settings);
        PointerSample Lose(Clock::time_point at, std::string_view why);

        const PinchDetector& Pinch() const { return m_pinch; }
        const FistDetector& Fist() const { return m_fist; }

        struct Jitter
        {
            double raw = 0.0;
            double smoothed = 0.0;
            double pointer = 0.0;
        };
        std::optional<Jitter> TakeJitter();

    private:
        struct Positions
        {
            Point2 raw;
            Point2 smoothed;
            Point2 pointer;
        };

        void MeasureJitter(Point2 raw, Point2 smoothed, Point2 pointer, float handSpeed);
        double SquaredPixelDistance(Point2 a, Point2 b) const;

        DesktopSize m_desktop;
        PointFilter m_filter;
        HandMotion m_motion;
        SlowMoveFilter m_slowMoves;
        ActiveArea m_area = kDefaultActiveArea;
        PinchDetector m_pinch;
        FistDetector m_fist;
        GestureLog m_log;
        std::optional<Positions> m_last;
        int m_stillFrames = 0;
        double m_rawSquares = 0.0;
        double m_smoothedSquares = 0.0;
        double m_pointerSquares = 0.0;
    };
}
