#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace se
{
    class Process
    {
    public:
        static constexpr int64_t Invalid = -1;

        static int64_t LaunchSelf(const std::vector<std::string>& arguments);
        static void Terminate(int64_t process);
        static int Run(const std::string& executable, const std::vector<std::string>& arguments,
                       const std::function<void(std::string_view)>& onOutput);
        static std::string GetApplicationDirectory();
        static void OpenFolder(const std::string& path);
    };
}
