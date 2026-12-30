#include "platform/Process.h"

#include <climits>
#include <csignal>
#include <spawn.h>
#include <sys/wait.h>
#include <crt_externs.h>
#include <mach-o/dyld.h>

namespace se
{
    int64_t Process::LaunchSelf(const std::vector<std::string>& arguments)
    {
        char path[PATH_MAX];
        uint32_t size = sizeof(path);
        if (_NSGetExecutablePath(path, &size) != 0)
        {
            return Invalid;
        }

        std::vector<char*> argv = { path };
        for (const auto& argument : arguments)
        {
            argv.push_back(const_cast<char*>(argument.c_str()));
        }
        argv.push_back(nullptr);

        pid_t pid = 0;
        return posix_spawn(&pid, path, nullptr, nullptr, argv.data(), *_NSGetEnviron()) == 0 ? pid : Invalid;
    }

    void Process::Terminate(const int64_t process)
    {
        if (process != Invalid)
        {
            kill(static_cast<pid_t>(process), SIGTERM);
            waitpid(static_cast<pid_t>(process), nullptr, 0);
        }
    }
}
