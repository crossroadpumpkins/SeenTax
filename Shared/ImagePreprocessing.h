#pragma once

#include <cstdint>
#include <span>

namespace seentax
{
    struct RgbImageView
    {
        std::span<const std::uint8_t> pixels;
        int width = 0;
        int height = 0;
    };

    struct Point2
    {
        float x = 0.0f;
        float y = 0.0f;

        bool operator==(const Point2&) const = default;
    };

    // Its "up" points along (sin r, -cos r), so matching the hand's direction makes it upright.
    struct SquareRegion
    {
        float centerX = 0.0f;
        float centerY = 0.0f;
        float size = 0.0f;
        float rotation = 0.0f;
    };

    // Clockwise on screen (image y grows downward).
    Point2 Rotate(Point2 vector, float radians);

    SquareRegion WholeImageRegion(int width, int height);

    // NHWC rows of 0..1, black outside the image; false on a size mismatch.
    [[nodiscard]] bool SampleRegionToTensor(const RgbImageView& image, const SquareRegion& region,
                                            int outputSize, std::span<float> tensor);

    Point2 ModelToImage(const SquareRegion& region, int outputSize, Point2 modelPoint);

    float MeanBrightness(const RgbImageView& image);

    float RotationFacing(Point2 from, Point2 to);

    [[nodiscard]] bool BgraToRgb(std::span<const std::uint8_t> bgra, int width, int height, int strideBytes,
                                 std::span<std::uint8_t> rgb);

    [[nodiscard]] bool DownscaleToBgra(const RgbImageView& image, int factor, std::span<std::uint8_t> bgra);
}
