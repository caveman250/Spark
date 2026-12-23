#pragma once

#include <atomic>
#include <cstdint>
#include <thread>

namespace se::profiling
{
    class ProfilerClient
    {
    public:
        ~ProfilerClient() { Stop(); }

        void Start(uint16_t port);
        void Stop();

    private:
        void Run(uint16_t port);

        std::thread m_Thread;
        std::atomic<bool> m_StopRequested = false;
    };
}
