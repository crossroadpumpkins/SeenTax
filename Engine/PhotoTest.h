#pragma once

#include <filesystem>

namespace seentax
{
    struct HandModels;

    int RunPhotoTest(const std::filesystem::path& photo, HandModels& models);
}
