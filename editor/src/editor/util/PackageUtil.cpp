#include "PackageUtil.h"

#include <filesystem>
#include <thread>
#include <vector>

#include "platform/Architecture.h"
#include "platform/Process.h"

namespace se::editor::util
{
    static void ReplaceCopy(const std::filesystem::path& source, const std::filesystem::path& destination)
    {
        std::filesystem::remove_all(destination);
        std::filesystem::create_directories(destination.parent_path());
        std::filesystem::copy(source, destination, std::filesystem::copy_options::recursive | std::filesystem::copy_options::copy_symlinks);
    }

    std::string PackageGame(const std::string_view architecture, const std::function<void(std::string_view)>& onOutput)
    {
        const auto appDir = std::filesystem::path(APP_DIR);
        const auto rootDir = appDir.parent_path();
        const auto buildDir = rootDir / "projects" / "package";
        const auto packageDir = appDir / "save" / "package";

        std::error_code removeError;
        std::filesystem::remove_all(buildDir, removeError);
        if (removeError)
        {
            return "could not clear " + buildDir.string() + ": " + removeError.message();
        }

        std::vector<std::string> configureArguments = {
            "-S", rootDir.string(),
            "-B", buildDir.string(),
            "-DCMAKE_BUILD_TYPE=RelWithDebInfo",
            "-DBUILD_SHARED_LIBS=OFF",
            "-DUSE_EDITOR=OFF",
            "-DDIST_BUILD=ON",
            "-DPACKAGE_BUILD=ON"
        };

        if (architecture.empty() || architecture == HostArchitecture)
        {
            configureArguments.insert(configureArguments.end(), {
                "-G", SPARK_CMAKE_GENERATOR,
                std::string("-DCMAKE_MAKE_PROGRAM=") + SPARK_CMAKE_MAKE_PROGRAM
            });
        }
        else
        {
            const auto vulkanDir = rootDir / "projects" / "vulkan" / architecture;
            std::filesystem::create_directories(vulkanDir.parent_path());

            const int fetched = Process::Run(SPARK_CMAKE_COMMAND, {
                "-DTARGET_ARCH=" + std::string(architecture),
                "-DHOST_ARCH=" + std::string(HostArchitecture),
                "-DROOT=" + vulkanDir.generic_string(),
                "-P", (rootDir / "spark" / "build" / "cmake" / "windows" / "FetchVulkanLibs.cmake").string()
            }, onOutput);
            if (fetched != 0)
            {
                return "could not fetch the Vulkan libraries";
            }

            if (std::string_view(SPARK_CMAKE_GENERATOR).starts_with("Visual Studio"))
            {
                configureArguments.insert(configureArguments.end(), { "-G", SPARK_CMAKE_GENERATOR });
            }

            const std::string libraryFolder = architecture == "ARM64" ? "Lib-ARM64" : "Lib-X64";
            configureArguments.insert(configureArguments.end(), {
                "-A", std::string(architecture),
                "-DVulkan_INCLUDE_DIR=" + (vulkanDir / "Include").generic_string(),
                "-DVulkan_LIBRARY=" + (vulkanDir / libraryFolder / "vulkan-1.lib").generic_string()
            });
        }

        const int configured = Process::Run(SPARK_CMAKE_COMMAND, configureArguments, onOutput);
        if (configured != 0)
        {
            return "CMake configure failed";
        }

        const int built = Process::Run(SPARK_CMAKE_COMMAND, {
            "--build", buildDir.string(),
            "--config", "Distribution",
            "--target", SPARK_GAME_TARGET,
            "--parallel", std::to_string(std::max(1u, std::thread::hardware_concurrency()))
        }, onOutput);
        if (built != 0)
        {
            return "build failed";
        }

        onOutput("Copying files...\n");
        try
        {
            for (const auto& entry : std::filesystem::directory_iterator(buildDir / "output"))
            {
                ReplaceCopy(entry.path(), packageDir / entry.path().filename());
            }
            for (const auto* folder : { "app/built", "app/config", "spark/engine/built" })
            {
                ReplaceCopy(rootDir / folder, packageDir / folder);
            }
        }
        catch (const std::filesystem::filesystem_error& error)
        {
            return error.what();
        }

        return {};
    }
}
