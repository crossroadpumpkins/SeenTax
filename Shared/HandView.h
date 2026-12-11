#pragma once

#include <cmath>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "HandLandmarks.h"
#include "ImagePreprocessing.h"

namespace seentax
{
    // A hand moves the pointer only with all 21 points in the picture and its palm toward the camera.
    // A hand holding a cup or a phone is usually sideways or partly out of view, so it holds the pointer.

    // 1 when the palm faces the camera, 0 edge-on. The 3D world landmarks make it independent of hand
    // size. The back of the hand counts as facing too: the model can't tell palm from back.
    inline float PalmFacing(const HandLandmarks& world)
    {
        const auto& wrist = world[IndexOf(HandJoint::Wrist)];
        const auto& index = world[IndexOf(HandJoint::IndexMcp)];
        const auto& pinky = world[IndexOf(HandJoint::PinkyMcp)];
        const float ax = index.x - wrist.x, ay = index.y - wrist.y, az = index.z - wrist.z;
        const float bx = pinky.x - wrist.x, by = pinky.y - wrist.y, bz = pinky.z - wrist.z;
        // Normal of the wrist, index-knuckle and pinky-knuckle triangle; z points at the camera.
        const float nx = ay * bz - az * by;
        const float ny = az * bx - ax * bz;
        const float nz = ax * by - ay * bx;
        const float length = std::sqrt(nx * nx + ny * ny + nz * nz);
        return length > 0.0f ? std::abs(nz) / length : 0.0f;
    }

    // The model guesses hidden points instead of flagging them, so the picture's edge is the only
    // visibility check there is.
    inline bool AllInside(std::span<const Point2, kLandmarkCount> landmarks, int width, int height)
    {
        for (const auto& point : landmarks)
        {
            if (!(point.x >= 0.0f && point.y >= 0.0f && point.x <= static_cast<float>(width) && point.y <= static_cast<float>(height)))
            {
                return false;
            }
        }
        return true;
    }

    struct HandView
    {
        bool allInside = false;
        float facing = 0.0f; // PalmFacing
    };

    enum class HandViewProblem : std::uint8_t
    {
        None,
        PartlyOutside,
        PalmTurned,
    };

    constexpr std::string_view Describe(HandViewProblem problem)
    {
        switch (problem)
        {
        case HandViewProblem::PartlyOutside:
            return "part of the hand outside the picture";
        case HandViewProblem::PalmTurned:
            return "palm turned away from the camera";
        case HandViewProblem::None:
            break;
        }
        return "whole hand in view";
    }

    // Start within 45 degrees of the camera, stop past 60: the gap keeps a hand at the limit from flickering.
    inline constexpr float kFacingToMove = 0.70f;
    inline constexpr float kFacingToStop = 0.50f;

    constexpr HandViewProblem ProblemOf(const HandView& view, bool moving)
    {
        if (!view.allInside)
        {
            return HandViewProblem::PartlyOutside;
        }
        return view.facing >= (moving ? kFacingToStop : kFacingToMove) ? HandViewProblem::None : HandViewProblem::PalmTurned;
    }

    // Called once a frame. A new hand is judged on its first frame; after that the answer flips only when
    // kChangeFrames frames in a row disagree, so one odd frame changes nothing.
    class HandViewGate
    {
    public:
        static constexpr int kChangeFrames = 2;

        // Nullopt when no hand is followed.
        void Update(std::optional<HandView> view)
        {
            if (!view)
            {
                m_problem.reset();
                m_disagreeing = 0;
                return;
            }
            const auto now = ProblemOf(*view, Moving());
            if (!m_problem || (now == HandViewProblem::None) == Moving())
            {
                m_problem = now; // a new hand, or the same answer with a possibly new reason
                m_disagreeing = 0;
                return;
            }
            if (++m_disagreeing >= kChangeFrames)
            {
                m_problem = now;
                m_disagreeing = 0;
            }
        }

        // A followed hand that may move the pointer.
        bool Moving() const { return m_problem == HandViewProblem::None; }

        // Why a followed hand holds the pointer; nullopt otherwise.
        std::optional<HandViewProblem> Problem() const
        {
            return m_problem && *m_problem != HandViewProblem::None ? m_problem : std::nullopt;
        }

    private:
        std::optional<HandViewProblem> m_problem; // nullopt: no hand
        int m_disagreeing = 0;
    };
}
