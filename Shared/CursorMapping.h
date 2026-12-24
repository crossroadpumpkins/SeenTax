#pragma once

#include <algorithm>
#include <span>

#include "HandLandmarks.h"
#include "ImagePreprocessing.h"

namespace seentax
{
    struct ActiveArea
    {
        float left = 0.0f;
        float top = 0.0f;
        float right = 1.0f;
        float bottom = 1.0f;

        bool operator==(const ActiveArea&) const = default;
    };

    inline constexpr ActiveArea kDefaultActiveArea{ 0.15f, 0.15f, 0.85f, 0.85f };

    // Raised from 150% on 2026-12-13 for less hand travel; hand shake on screen is about a third larger.
    inline constexpr int kPointerSpeedPercent = 200;

    // (std::min) in parentheses: the Control Panel's <windows.h> defines a min macro that would replace it.
    inline constexpr float kActiveAreaSize =
        (std::min)((kDefaultActiveArea.right - kDefaultActiveArea.left) * 100.0f / static_cast<float>(kPointerSpeedPercent), 1.0f);

    // In picture fractions, measured from PointerAnchor.
    struct HandReach
    {
        float left = 0.0f;
        float top = 0.0f;
        float right = 0.0f;
        float bottom = 0.0f;
    };

    ActiveArea ActiveAreaFor(Point2 center);

    Point2 PointerAnchor(std::span<const Point2, kLandmarkCount> landmarks);

    HandReach ReachPastAnchor(std::span<const Point2, kLandmarkCount> landmarks, int imageWidth, int imageHeight);

    Point2 KeepHandInPicture(Point2 areaCenter, const HandReach& reach);

    Point2 ImageToAreaFraction(Point2 imagePoint, int imageWidth, int imageHeight, const ActiveArea& area, bool mirror);

    Point2 ImageToScreenFraction(Point2 imagePoint, int imageWidth, int imageHeight, const ActiveArea& area, bool mirror);

    Point2 AreaCenterFor(Point2 pictureFraction, Point2 screenFraction, const ActiveArea& area, bool mirror);
}
