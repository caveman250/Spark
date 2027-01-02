#pragma once

#include <string_view>
#include <vector>

namespace se
{
#if defined(_M_ARM64) || defined(__aarch64__) || defined(__arm64__)
    inline constexpr std::string_view HostArchitecture = "ARM64";
#else
    inline constexpr std::string_view HostArchitecture = "x64";
#endif

    inline std::vector<std::string_view> GetPackageArchitectures()
    {
#if SPARK_PLATFORM_WINDOWS
        return { "x64", "ARM64" };
#else
        return {};
#endif
    }
}
