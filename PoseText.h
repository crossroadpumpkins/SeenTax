#pragma once

#include <winrt/base.h>

#include "Settings.h"

// What the Control Panel calls each hand pose (Shared\Settings.h) and how it tells someone to make it. The
// settings window and the instructions both use these, so a pose reads the same in both.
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
        case Pose::MiddleTap:
            return L"Middle tap";
        case Pose::MiddleDoubleTap:
            return L"Middle double tap";
        case Pose::MiddleHold:
            return L"Middle hold";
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
            return L"Hold your thumb and index finger together.";
        case Pose::MiddleTap:
            return L"Touch your thumb and middle finger together, then let go.";
        case Pose::MiddleDoubleTap:
            return L"Touch your thumb and middle finger together twice, quickly.";
        case Pose::MiddleHold:
            return L"Hold your thumb and middle finger together.";
        case Pose::Fist:
            return L"Make a quick fist, then open your hand.";
        case Pose::Off:
            break;
        }
        return L"Off: pick a pose for it in Settings.";
    }
}
