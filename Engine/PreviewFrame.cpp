#include "PreviewFrame.h"

#include <algorithm>
#include <cstring>
#include <span>

#include "Gestures/GesturePipeline.h"
#include "ImagePreprocessing.h"
#include "Kernel/HandLandmarkModel.h"

namespace seentax
{
    std::optional<std::vector<std::uint8_t>> MakePreview(const CameraFrame& frame, const TrackedFrame& tracked, const PreviewStatus& status,
                                                         const GesturePipeline& gestures)
    {
        const int factor = PreviewScale(frame.width, frame.height);
        const auto toPicture = [factor](Point2 point) { return Point2{ point.x / factor, point.y / factor }; };
        PreviewHeader header{
            .width = static_cast<std::uint32_t>(frame.width / factor),
            .height = static_cast<std::uint32_t>(frame.height / factor),
            .fps = static_cast<float>(status.fps),
            .handPresence = tracked.model ? tracked.model->handPresence : 0.0f,
            .cursor = status.cursor,
            .hand = tracked.model ? HandOf(*tracked.model) : Hand::Right,
            .distance = status.distance,
            .handCheck = tracked.check,
            .handFound = tracked.handFound,
            .otherHandFound = tracked.otherHand.has_value(),
            .switchingHands = tracked.switchingHands,
            .tooDark = status.tooDark,
            .calibrationSecondsLeft = static_cast<std::uint8_t>(std::clamp(status.calibrationSecondsLeft, 0, 255)),
        };
        gestures.FillPreview(header);
        if (tracked.handFound)
        {
            const auto spot = gestures.PointedSpot(frame, tracked);
            header.anchor = toPicture({ spot.x * static_cast<float>(frame.width), spot.y * static_cast<float>(frame.height) });
            std::ranges::transform(tracked.landmarks, header.landmarks.begin(), toPicture);
        }
        if (tracked.otherHand)
        {
            std::ranges::transform(tracked.otherHand->landmarks, header.otherLandmarks.begin(), toPicture);
        }

        std::vector<std::uint8_t> message(sizeof(header) + PreviewPixelBytes(header));
        std::memcpy(message.data(), &header, sizeof(header));
        if (!DownscaleToBgra(frame.View(), factor, std::span(message).subspan(sizeof(header))))
        {
            return std::nullopt;
        }
        return message;
    }
}
