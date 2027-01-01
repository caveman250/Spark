#include "platform/Process.h"

#include <cerrno>
#include <climits>
#include <csignal>
#include <fcntl.h>
#include <filesystem>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;

namespace se
{
    int64_t Process::LaunchSelf(const std::vector<std::string>& arguments)
    {
        char path[PATH_MAX] = {};
        if (readlink("/proc/self/exe", path, sizeof(path) - 1) <= 0)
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
        return posix_spawn(&pid, path, nullptr, nullptr, argv.data(), environ) == 0 ? pid : Invalid;
    }

    void Process::Terminate(const int64_t process)
    {
        if (process != Invalid)
        {
            kill(static_cast<pid_t>(process), SIGTERM);
            waitpid(static_cast<pid_t>(process), nullptr, 0);
        }
    }

    int Process::Run(const std::string& executable, const std::vector<std::string>& arguments,
                     const std::function<void(std::string_view)>& onOutput)
    {
        std::vector<char*> argv = { const_cast<char*>(executable.c_str()) };
        for (const auto& argument : arguments)
        {
            argv.push_back(const_cast<char*>(argument.c_str()));
        }
        argv.push_back(nullptr);

        int output[2] = {};
        if (pipe(output) != 0)
        {
            return -1;
        }
        fcntl(output[0], F_SETFD, FD_CLOEXEC);
        fcntl(output[1], F_SETFD, FD_CLOEXEC);

        posix_spawn_file_actions_t actions;
        posix_spawn_file_actions_init(&actions);
        posix_spawn_file_actions_adddup2(&actions, output[1], STDOUT_FILENO);
        posix_spawn_file_actions_adddup2(&actions, output[1], STDERR_FILENO);

        pid_t pid = 0;
        const int spawned = posix_spawn(&pid, executable.c_str(), &actions, nullptr, argv.data(), environ);
        posix_spawn_file_actions_destroy(&actions);
        close(output[1]);

        char buffer[4096];
        ssize_t count = 0;
        while (spawned == 0 && ((count = read(output[0], buffer, sizeof(buffer))) > 0 || (count < 0 && errno == EINTR)))
        {
            if (count > 0)
            {
                onOutput({ buffer, static_cast<size_t>(count) });
            }
        }
        close(output[0]);

        int status = 0;
        if (spawned != 0 || waitpid(pid, &status, 0) != pid)
        {
            return -1;
        }
        return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    }

    void Process::OpenFolder(const std::string& path)
    {
        const char* argv[] = { "xdg-open", path.c_str(), nullptr };
        pid_t pid = 0;
        posix_spawnp(&pid, argv[0], nullptr, nullptr, const_cast<char**>(argv), environ);
    }

    std::string Process::GetApplicationDirectory()
    {
        return std::filesystem::canonical("/proc/self/exe").parent_path().string();
    }
}
