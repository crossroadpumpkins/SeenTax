#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <type_traits>

#include "CursorMapping.h"
#include "HandCheck.h"
#include "HandLandmarks.h"
#include "HandRegion.h"
#include "ImagePreprocessing.h"
#include "Pinch.h"
#include "PointerController.h"

namespace seentax
{
    inline std::wstring PreviewPipeName(std::uint32_t sessionId)
    {
        return std::format(L"\\\\.\\pipe\\SeenTax.Preview.{}", sessionId);
    }

    inline constexpr int kPreviewMaxWidth = 320;
    inline constexpr int kPreviewMaxHeight = 240;

    constexpr int PreviewScale(int width, int height)
    {
        const int byWidth = (width + kPreviewMaxWidth - 1) / kPreviewMaxWidth;
        const int byHeight = (height + kPreviewMaxHeight - 1) / kPreviewMaxHeight;
        const int factor = byWidth > byHeight ? byWidth : byHeight;
        return factor > 1 ? factor : 1;
    }

    enum class CursorMode : std::uint8_t
    {
        On,
        DryRun,
    };

    // Raw bytes, same compiler in both apps; points are unmirrored picture pixels.
    struct PreviewHeader
    {
        std::uint32_t width = 0;
        std::uint32_t height = 0;
        float fps = 0.0f;
        float handPresence = 0.0f;
        float pinchRatio = 0.0f;
        float pinchThreshold = 0.0f;
        float fistRatio = 0.0f;
        GestureEvent lastEvent = GestureEvent::None;
        float lastEventAgeMs = 0.0f;
        PinchBlocker blocker = PinchBlocker::None;
        CursorMode cursor = CursorMode::On;
        Hand hand = Hand::Right;
        HandDistance distance = HandDistance::Unknown;
        HandCheck handCheck = HandCheck::NoHand;
        bool handFound = false;
        bool switchingHands = false;
        bool pinched = false;
        bool fist = false;
        bool fistUsed = false;
        bool tooDark = false;
        std::uint8_t calibrationSecondsLeft = 0;
        ActiveArea activeArea;
        Point2 anchor;
        std::array<Point2, kLandmarkCount> landmarks{};
    };
    static_assert(std::is_trivially_copyable_v<PreviewHeader>);

    constexpr std::size_t PreviewPixelBytes(const PreviewHeader& header)
    {
        return std::size_t{ header.width } * header.height * 4;
    }

    inline constexpr std::size_t kMaxPreviewMessageBytes = sizeof(PreviewHeader) + std::size_t{ kPreviewMaxWidth } * kPreviewMaxHeight * 4;
}
