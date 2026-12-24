#include "GestureLog.h"

#include <algorithm>
#include <format>
#include <string>

#include "Log.h"

namespace seentax
{
    namespace
    {
        constexpr float kNearPinch = PinchDetector::kPressBelow + 0.05f;

        std::string NearMissReason(PinchBlocker blocker)
        {
            if (blocker != PinchBlocker::None)
            {
                return std::string(Describe(blocker));
            }
            return std::format("Value is above {:.2f}", PinchDetector::kPressBelow);
        }
    }

    void GestureLog::Pinch(const PinchDetector& detector, Clock::time_point at)
    {
        NotePinch(detector, at);
        NoteNearMiss(detector);
    }

    void GestureLog::NotePinch(const PinchDetector& detector, Clock::time_point at)
    {
        const float ratio = detector.Ratio();
        if (detector.Pinched() && !m_pinch)
        {
            m_pinch = PinchInProgress{ at, ratio };
            Log("         pinch started (pinch value {:.2f})", ratio);
        }
        else if (detector.Pinched())
        {
            m_pinch->lowestRatio = std::min(m_pinch->lowestRatio, ratio);
        }
        else
        {
            EndPinch(at, "let go");
        }
    }

    void GestureLog::NoteNearMiss(const PinchDetector& detector)
    {
        const float ratio = detector.Ratio();
        const PinchBlocker blocker = detector.Blocker();
        if (detector.Pinched())
        {
            m_nearMiss.reset();
            m_nearMissArmed = false;
            return;
        }
        if (ratio >= kNearPinch)
        {
            if (m_nearMiss)
            {
                Log("         fingers closed (lowest pinch value {:.2f}) no pinch detected: {}", m_nearMiss->lowestRatio, NearMissReason(m_nearMiss->blocker));
                m_nearMiss.reset();
            }
            m_nearMissArmed = true;
            return;
        }
        if (!m_nearMissArmed)
        {
            return;
        }
        if (!m_nearMiss)
        {
            m_nearMiss = NearMiss{ ratio, blocker };
        }
        m_nearMiss->lowestRatio = std::min(m_nearMiss->lowestRatio, ratio);
        if (blocker != PinchBlocker::None)
        {
            m_nearMiss->blocker = blocker;
        }
    }

    void GestureLog::Fist(const FistDetector& detector, Clock::time_point at)
    {
        const float ratio = detector.Ratio();
        if (detector.Closed() && !m_fistClosedAt)
        {
            m_fistClosedAt = at;
            m_lowestFistRatio = ratio;
            Log("         fist closed (fist value {:.2f})", ratio);
        }
        else if (detector.Closed())
        {
            m_lowestFistRatio = std::min(m_lowestFistRatio, ratio);
        }
        else
        {
            EndFist(at, "opened");
        }
    }

    void GestureLog::End(Clock::time_point at, std::string_view why)
    {
        EndPinch(at, why);
        m_nearMiss.reset();
        m_nearMissArmed = true;
        EndFist(at, why);
    }

    void GestureLog::EndPinch(Clock::time_point at, std::string_view how)
    {
        if (m_pinch)
        {
            Log("         pinch ended ({}) after {:.0f} ms, lowest pinch value {:.2f}", how, MillisecondsBetween(m_pinch->started, at), m_pinch->lowestRatio);
            m_pinch.reset();
        }
    }

    void GestureLog::EndFist(Clock::time_point at, std::string_view how)
    {
        if (m_fistClosedAt)
        {
            Log("         fist opened ({}) after {:.0f} ms, lowest fist value {:.2f}", how, MillisecondsBetween(*m_fistClosedAt, at), m_lowestFistRatio);
            m_fistClosedAt.reset();
        }
    }
}
