#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace se
{
    class Process
    {
    public:
        static constexpr int64_t Invalid = -1;

        static int64_t LaunchSelf(const std::vector<std::string>& arguments);
        static void Terminate(int64_t process);
    };
}
