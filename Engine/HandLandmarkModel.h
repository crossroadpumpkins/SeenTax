#pragma once

#include <cstddef>
#include <filesystem>
#include <span>
#include <string>

#include "HandLandmarks.h"
#include "OnnxModel.h"

namespace seentax
{
    struct HandLandmarkResult
    {
        HandLandmarks landmarks{};
        float handPresence = 0.0f;
        float handedness = 0.0f;
        HandLandmarks worldLandmarks{};
    };

    constexpr Hand HandOf(const HandLandmarkResult& result)
    {
        return result.handedness > 0.5f ? Hand::Right : Hand::Left;
    }

    // MediaPipe's hand landmark model (hand_landmark_lite).
    class HandLandmarkModel
    {
    public:
        static constexpr int kInputSize = 224;
        static constexpr std::size_t kInputTensorSize = static_cast<std::size_t>(kInputSize) * kInputSize * 3;

        HandLandmarkModel(Ort::Env& env, const std::filesystem::path& modelPath);

        void UseDevice(InferenceDevice device) { m_model.UseDevice(device); }
        const std::string& DeviceName() const { return m_model.DeviceName(); }
        std::string Signature() const { return m_model.Signature(); }

        HandLandmarkResult Run(std::span<float> inputTensor);

    private:
        OnnxModel m_model;
    };
}
