#pragma once

#include <winrt/base.h>

#include "Settings.h"

// Pose names and instructions, shared so a pose reads the same everywhere.
namespace seentax
{
    inline winrt::hstring PoseLabel(Pose pose)
    {
        switch (pose)
        {
        case Pose::IndexTap:
            return L"Index tap";
        case Pose::IndexDoubleTap:
            return L"Index double tap";
        case Pose::IndexHold:
            return L"Index hold";
        case Pose::IndexHoldAndMove:
            return L"Index hold, then move";
        case Pose::IndexMove:
            return L"Index pinch and move";
        case Pose::Fist:
            return L"Fist";
        case Pose::Off:
            break;
        }
        return L"Off";
    }

    inline winrt::hstring PoseHowTo(Pose pose)
    {
        switch (pose)
        {
        case Pose::IndexTap:
            return L"Touch your thumb and index finger together, then let go.";
        case Pose::IndexDoubleTap:
            return L"Touch your thumb and index finger together twice, quickly.";
        case Pose::IndexHold:
            return L"Hold your thumb and index finger together and keep your hand still for a moment, then let go.";
        case Pose::IndexHoldAndMove:
            return L"Hold your thumb and index finger together and keep your hand still for a moment.";
        case Pose::IndexMove:
            return L"Touch your thumb and index finger together and move your hand up or down right away. The page follows your hand, as on a phone. Let go to stop.";
        case Pose::Fist:
            return L"Make a quick fist, then open your hand.";
        case Pose::Off:
            break;
        }
        return L"Off: pick a pose for it in Settings.";
    }
}
