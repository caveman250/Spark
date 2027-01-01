#include "platform/Process.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>

#include <filesystem>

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

    int Process::Run(const std::string& executable, const std::vector<std::string>& arguments,
                     const std::function<void(std::string_view)>& onOutput)
    {
        std::string commandLine = "\"" + executable + "\"";
        for (const auto& argument : arguments)
        {
            commandLine += " \"" + argument + "\"";
        }

        SECURITY_ATTRIBUTES security = { sizeof(security), nullptr, TRUE };
        HANDLE readPipe = nullptr;
        HANDLE writePipe = nullptr;
        if (!CreatePipe(&readPipe, &writePipe, &security, 0))
        {
            return -1;
        }
        SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);

        STARTUPINFOA startup = {};
        startup.cb = sizeof(startup);
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
        startup.hStdOutput = writePipe;
        startup.hStdError = writePipe;
        PROCESS_INFORMATION info = {};
        const BOOL created = CreateProcessA(executable.c_str(), commandLine.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &info);
        CloseHandle(writePipe);
        if (!created)
        {
            CloseHandle(readPipe);
            return -1;
        }

        bool running = true;
        while (running)
        {
            running = WaitForSingleObject(info.hProcess, 20) == WAIT_TIMEOUT;

            char buffer[4096];
            DWORD available = 0;
            DWORD count = 0;
            while (PeekNamedPipe(readPipe, nullptr, 0, nullptr, &available, nullptr) && available > 0 &&
                   ReadFile(readPipe, buffer, sizeof(buffer), &count, nullptr) && count > 0)
            {
                onOutput({ buffer, count });
            }
        }
        CloseHandle(readPipe);

        DWORD exitCode = 1;
        GetExitCodeProcess(info.hProcess, &exitCode);
        CloseHandle(info.hThread);
        CloseHandle(info.hProcess);
        return static_cast<int>(exitCode);
    }

    void Process::OpenFolder(const std::string& path)
    {
        ShellExecuteA(nullptr, "open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }

    std::string Process::GetApplicationDirectory()
    {
        char path[MAX_PATH] = {};
        if (GetModuleFileNameA(nullptr, path, MAX_PATH) == 0)
        {
            return {};
        }
        return std::filesystem::path(path).parent_path().string();
    }
}
