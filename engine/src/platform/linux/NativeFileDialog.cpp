#include "spark.h"

#include "platform/NativeFileDialog.h"

#if SPARK_PLATFORM_LINUX

#include <sys/wait.h>

#include <thread>

namespace se
{
    namespace
    {
        constexpr int CommandNotFound = 127;

        std::string Quote(const std::string& text)
        {
            std::string quoted = "'";
            for (const char character : text)
            {
                if (character == '\'')
                {
                    quoted += "'\\''";
                }
                else
                {
                    quoted += character;
                }
            }
            return quoted + "'";
        }

        int Run(const std::string& command, std::string& output)
        {
            output.clear();
            FILE* pipe = popen(command.c_str(), "r");
            if (!pipe)
            {
                return -1;
            }

            char buffer[4096];
            while (fgets(buffer, sizeof(buffer), pipe))
            {
                output += buffer;
            }
            const int status = pclose(pipe);
            while (!output.empty() && output.back() == '\n')
            {
                output.pop_back();
            }
            return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
        }

        std::string RunDialog(const NativeFileDialogMode mode, const NativeFileDialogOptions& options)
        {
            const bool save = mode == NativeFileDialogMode::Save;

            std::string zenity = "zenity --file-selection --title=" + Quote(options.title) +
                " --file-filter=" + Quote(options.typeName + " | *." + options.extension);
            if (save)
            {
                zenity += " --save --confirm-overwrite --filename=" + Quote(options.defaultName);
            }

            std::string output;
            int status = Run(zenity, output);
            if (status == CommandNotFound)
            {
                const std::string kdialog = std::string("kdialog --title ") + Quote(options.title) +
                    (save ? " --getsavefilename " + Quote(options.defaultName) : std::string(" --getopenfilename .")) +
                    " " + Quote("*." + options.extension);
                status = Run(kdialog, output);
            }

            if (status == CommandNotFound)
            {
                debug::Log::Error("File dialogs need zenity or kdialog to be installed.");
            }
            return status == 0 ? output : std::string();
        }
    }

    std::future<std::string> detail::ShowNativeFileDialog(const NativeFileDialogMode mode, const NativeFileDialogOptions& options)
    {
        std::promise<std::string> promise;
        auto result = promise.get_future();
        std::thread([mode, options, promise = std::move(promise)]() mutable
        {
            promise.set_value(RunDialog(mode, options));
        }).detach();
        return result;
    }
}

#endif
