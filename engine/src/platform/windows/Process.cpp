#include "platform/Process.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace se
{
    int64_t Process::LaunchSelf(const std::vector<std::string>& arguments)
    {
        char path[MAX_PATH] = {};
        if (GetModuleFileNameA(nullptr, path, MAX_PATH) == 0)
        {
            return Invalid;
        }

        std::string commandLine = std::string("\"") + path + "\"";
        for (const auto& argument : arguments)
        {
            commandLine += " \"" + argument + "\"";
        }

        STARTUPINFOA startup = {};
        startup.cb = sizeof(startup);
        PROCESS_INFORMATION info = {};
        if (!CreateProcessA(path, commandLine.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &info))
        {
            return Invalid;
        }

        CloseHandle(info.hThread);
        return reinterpret_cast<int64_t>(info.hProcess);
    }

    void Process::Terminate(const int64_t process)
    {
        if (process != Invalid)
        {
            const auto handle = reinterpret_cast<HANDLE>(process);
            TerminateProcess(handle, 0);
            CloseHandle(handle);
        }
    }
}
