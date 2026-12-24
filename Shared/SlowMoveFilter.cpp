#include "pch.h"
#include "SlowMoveFilter.h"

#include <algorithm>
#include <cmath>

namespace seentax
{
    namespace
    {
        Point2 ClampToScreen(Point2 point)
        {
            return { std::clamp(point.x, 0.0f, 1.0f), std::clamp(point.y, 0.0f, 1.0f) };
        }

        // Otherwise lag left from slow moves would keep the pointer short of a screen edge, where the clamped target stops.
        float ShrinkLagAtEdge(float lag, float from, float to)
        {
            const float pushedPastEnd = std::max(to, 1.0f) - std::max(from, 1.0f);
            const float pushedPastStart = std::min(to, 0.0f) - std::min(from, 0.0f);
            if (lag < 0.0f && pushedPastEnd > 0.0f)
            {
                return std::min(lag + pushedPastEnd, 0.0f);
            }
            if (lag > 0.0f && pushedPastStart < 0.0f)
            {
                return std::max(lag + pushedPastStart, 0.0f);
            }
            return lag;
        }
    }

    Point2 SlowMoveFilter::Update(Point2 target, float handSpeed)
    {
        const Point2 onScreen = ClampToScreen(target);
        if (m_lastTarget)
        {
            const Point2 lastOnScreen = ClampToScreen(*m_lastTarget);
            const Point2 move{ onScreen.x - lastOnScreen.x, onScreen.y - lastOnScreen.y };
            if (handSpeed < kSlowBelow)
            {
                const float holdBack = 1.0f - handSpeed / kSlowBelow;
                m_lag = { m_lag.x - holdBack * move.x, m_lag.y - holdBack * move.y };
            }
            else
            {
                const float remaining = std::exp(-std::hypot(move.x, move.y) / kCatchUpDistance);
                m_lag = { m_lag.x * remaining, m_lag.y * remaining };
            }
            m_lag = { ShrinkLagAtEdge(m_lag.x, m_lastTarget->x, target.x), ShrinkLagAtEdge(m_lag.y, m_lastTarget->y, target.y) };
        }
        m_lastTarget = target;
        const Point2 pointer = ClampToScreen({ onScreen.x + m_lag.x, onScreen.y + m_lag.y });
        m_lag = { pointer.x - onScreen.x, pointer.y - onScreen.y };
        return pointer;
    }
}
