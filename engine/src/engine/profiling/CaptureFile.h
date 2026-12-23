#pragma once

#include <optional>
#include <string>

#include "engine/profiling/Profiler.h"

namespace se::profiling
{
    constexpr const char* CaptureFileExtension = "sprof";

    bool SaveCaptureFile(const std::string& path, const ProfilerSnapshot& snapshot);
    std::optional<ProfilerSnapshot> LoadCaptureFile(const std::string& path);
}
