#include "engine/Application.h"
#include "platform/PlatformRunLoop.h"

#if SPARK_EDITOR

namespace
{
    class ProfilerApplication final : public se::Application
    {
    protected:
        void InitEditor() override { GetEditor()->InitStandaloneProfiler(); }

        void ConnectToProfiler() override {}

        std::string GetPrefsPath() const override { return "/save/profiler_prefs.json"; }
    };
}

int main(int, char*[])
{
    se::Application::CreateInstance<ProfilerApplication>();
    auto* runLoop = se::PlatformRunLoop::CreatePlatformRunloop();
    runLoop->Run();
    runLoop->Shutdown();
}

#else

int main(int, char*[])
{
    se::debug::Log::Error("SparkProfiler needs an editor build.");
    return -1;
}

#endif
