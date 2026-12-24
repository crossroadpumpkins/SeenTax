#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <optional>
#include <vector>

#include "HandCheck.h"
#include "HandLandmarks.h"
#include "HandModels.h"
#include "ImagePreprocessing.h"
#include "PalmDetection.h"
#include "Timing.h"

namespace seentax
{
    struct TrackedFrame
    {
        bool ranPalmDetector = false;
        std::optional<PalmDetection> palm;              // image pixels
        std::optional<SquareRegion> handRegion;
        std::optional<HandLandmarkResult> model;
        HandCheck check = HandCheck::NoHand;
        bool handFound = false;
        bool switchingHands = false;
        bool newHand = false;
        std::array<Point2, kLandmarkCount> landmarks{}; // image pixels
    };

    // In image pixels.
    float LargestMove(const TrackedFrame& from, const TrackedFrame& to);

    class HandTracker
    {
    public:
        static constexpr std::size_t kMaxPalmsTried = 2;
        static constexpr std::chrono::milliseconds kSwitchHandsAfter{ 500 };
        static constexpr float kSameHandDistance = 1.0f;
        static constexpr float kFailedCandidateDistance = 0.5f;
        static constexpr float kLookAgainEnlarge = 1.5f;
        static constexpr std::chrono::milliseconds kPredictWithin{ 100 };

        // The models must outlive the tracker.
        explicit HandTracker(HandModels& models);

        TrackedFrame Process(const RgbImageView& image, Clock::time_point time);

    private:
        TrackedFrame Follow(const RgbImageView& image, const SquareRegion& region, Clock::time_point time);
        TrackedFrame Search(const RgbImageView& image, Clock::time_point time);
        std::optional<TrackedFrame> LookAgain(const RgbImageView& image, Clock::time_point time);
        bool IsActiveHand(const TrackedFrame& frame) const;
        void Keep(TrackedFrame& frame, Clock::time_point time);
        void FindLandmarks(const RgbImageView& image, TrackedFrame& frame);
        HandLandmarkResult RunLandmarkModel(const RgbImageView& image, const SquareRegion& region);
        std::vector<PalmDetection> DetectPalms(const RgbImageView& image);

        HandModels& m_models;
        HandVerifier m_verifier;
        std::optional<SquareRegion> m_followRegion;
        bool m_checkingNewHand = false;
        std::optional<SquareRegion> m_failedCandidate;
        std::optional<SquareRegion> m_activeRegion;
        Clock::time_point m_activeSeenAt{};
        std::vector<float> m_palmTensor;            // reused, not reallocated every frame
        std::vector<float> m_handTensor;
    };
}
