#pragma once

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

    // Fixed at 130%: the hand covers the screen with a square 1/1.3 the size of kDefaultActiveArea.
    inline constexpr int kPointerSpeedPercent = 130;

    ActiveArea ActiveAreaFor(Point2 center);

    Point2 PointerAnchor(std::span<const Point2, kLandmarkCount> landmarks);

    Point2 ImageToAreaFraction(Point2 imagePoint, int imageWidth, int imageHeight, const ActiveArea& area, bool mirror);

    Point2 ImageToScreenFraction(Point2 imagePoint, int imageWidth, int imageHeight, const ActiveArea& area, bool mirror);

    Point2 AreaCenterFor(Point2 pictureFraction, Point2 screenFraction, const ActiveArea& area, bool mirror);
}
