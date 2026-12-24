#include "pch.h"
#include "HandMotion.h"

namespace seentax
{
    namespace
    {
        float SecondsBetween(HandMotion::Time from, HandMotion::Time to)
        {
            return std::chrono::duration<float>(to - from).count();
        }
    }

    void HandMotion::Update(Point2 position, Time time)
    {
        if (!m_recent.empty() && time <= m_recent.back().time)
        {
            return;
        }
        m_recent.push_back({ position, time });
        // Two samples stay even after a long frame gap, so a hiccup mid-move doesn't read as a still hand.
        while (m_recent.size() > 2 && time - m_recent.front().time > kWindow)
        {
            m_recent.pop_front();
        }
        m_velocity = Slope();
    }

    // Least squares over the window: frame timing jitter and landmark noise average out, and a steady move reads its exact speed.
    Point2 HandMotion::Slope() const
    {
        if (m_recent.size() < 2)
        {
            return {};
        }
        const auto origin = m_recent.front().time;
        const float count = static_cast<float>(m_recent.size());
        float meanT = 0.0f;
        Point2 mean;
        for (const auto& sample : m_recent)
        {
            meanT += SecondsBetween(origin, sample.time) / count;
            mean.x += sample.position.x / count;
            mean.y += sample.position.y / count;
        }
        float spreadT = 0.0f;
        Point2 together;
        for (const auto& sample : m_recent)
        {
            const float t = SecondsBetween(origin, sample.time) - meanT;
            spreadT += t * t;
            together.x += t * (sample.position.x - mean.x);
            together.y += t * (sample.position.y - mean.y);
        }
        if (spreadT <= 0.0f)
        {
            return {};
        }
        return { together.x / spreadT, together.y / spreadT };
    }
}
