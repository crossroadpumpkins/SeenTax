#include "pch.h"
#include "MovementPrecision.h"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace seentax
{
    Point2 PrecisionPointer::Update(Point2 target, Time time)
    {
        if (m_last)
        {
            const Point2 delta{ target.x - m_last->target.x, target.y - m_last->target.y };
            const float distance = std::hypot(delta.x, delta.y);
            const float seconds = std::chrono::duration<float>(time - m_last->time).count();
            const float speed = seconds > 0.0f ? distance / seconds : 0.0f;
            if (speed < kPreciseBelow)
            {
                const float heldBack = 1.0f - speed / kPreciseBelow;
                m_offset = { m_offset.x - heldBack * delta.x, m_offset.y - heldBack * delta.y };
            }
            else
            {
                const float kept = std::exp(-distance / kCatchUpDistance);
                m_offset = { m_offset.x * kept, m_offset.y * kept };
            }
        }
        m_last = Step{ target, time };
        const Point2 pointer{ std::clamp(target.x + m_offset.x, 0.0f, 1.0f), std::clamp(target.y + m_offset.y, 0.0f, 1.0f) };
        m_offset = { pointer.x - target.x, pointer.y - target.y };
        return pointer;
    }
}
