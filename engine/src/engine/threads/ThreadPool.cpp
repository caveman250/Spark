#include "ThreadPool.h"

#include "engine/threads/util/ThreadUtil.h"

#include "engine/profiling/Profiler.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>

#if SPARK_PLATFORM_MAC
#include <pthread/qos.h>
#include <sys/sysctl.h>
#endif

namespace se::threads
{
    enum class CoreType
    {
        Performance,
        Efficiency,
        Unknown
    };

    enum class ThreadRole
    {
        Main,
        RenderReserved,
        EcsWorker
    };

    struct ThreadInfo
    {
        size_t index = 0;
        ThreadRole role = ThreadRole::EcsWorker;
        CoreType coreType = CoreType::Unknown;
    };

    namespace
    {
        struct CpuTopology
        {
            size_t threadCount = 0;
            size_t performanceCoreCount = 0;
            size_t efficiencyCoreCount = 0;
            bool coreTypesKnown = false;
        };

#if SPARK_PLATFORM_MAC
        bool ReadSysctlCount(const char* name, size_t& value)
        {
            uint32_t count = 0;
            size_t size = sizeof(count);
            if (sysctlbyname(name, &count, &size, nullptr, 0) != 0 || count == 0)
            {
                return false;
            }

            value = count;
            return true;
        }
#endif

        CpuTopology GetCpuTopology()
        {
            CpuTopology topology;
#if SPARK_PLATFORM_MAC
            size_t physicalCoreCount = 0;
            size_t performanceCoreCount = 0;
            size_t efficiencyCoreCount = 0;
            const bool hasPhysicalCoreCount = ReadSysctlCount("hw.physicalcpu", physicalCoreCount);
            const bool hasPerformanceCount = ReadSysctlCount("hw.perflevel0.physicalcpu", performanceCoreCount);
            const bool hasEfficiencyCount = ReadSysctlCount("hw.perflevel1.physicalcpu", efficiencyCoreCount);

            if (hasPerformanceCount && hasEfficiencyCount)
            {
                topology.performanceCoreCount = performanceCoreCount;
                topology.efficiencyCoreCount = efficiencyCoreCount;
                topology.threadCount = performanceCoreCount + efficiencyCoreCount;
                topology.coreTypesKnown = topology.threadCount > 0;
            }
            else if (hasPerformanceCount && hasPhysicalCoreCount && performanceCoreCount == physicalCoreCount)
            {
                topology.threadCount = physicalCoreCount;
                topology.performanceCoreCount = physicalCoreCount;
                topology.coreTypesKnown = true;
            }
            else if (hasPhysicalCoreCount)
            {
                topology.threadCount = physicalCoreCount;
            }
#endif

            if (topology.threadCount == 0)
            {
                topology.threadCount = std::thread::hardware_concurrency();
            }
            if (topology.threadCount == 0)
            {
                topology.threadCount = 1;
            }

            return topology;
        }

        CoreType GetCoreType(const CpuTopology& topology, const size_t index)
        {
            if (!topology.coreTypesKnown)
            {
                return CoreType::Unknown;
            }
            if (index < topology.performanceCoreCount)
            {
                return CoreType::Performance;
            }
            if (index < topology.performanceCoreCount + topology.efficiencyCoreCount)
            {
                return CoreType::Efficiency;
            }
            return CoreType::Unknown;
        }

        std::string GetProfilerThreadName(const ThreadInfo& info)
        {
            size_t index = info.index;

            const char* coreName = "Thread";
            switch (info.role)
            {
            case ThreadRole::Main:
                coreName = "Main";
                break;
            case ThreadRole::RenderReserved:
                index--;
                coreName = "Render";
                break;
            case ThreadRole::EcsWorker:
                index -= 2;
                coreName = "ECS";
                break;
            }

            const char* coreTypeName = "Unknown";
            switch (info.coreType)
            {
                case CoreType::Performance:
                    coreTypeName = "Perf";
                    break;
                case CoreType::Efficiency:
                    coreTypeName = "Efficiency";
                    break;
                case CoreType::Unknown:
                    break;
            }
            return std::format("{}{:2} ({})", coreName, index, coreTypeName);
        }

        void RegisterProfilerThread(const ThreadInfo& info)
        {
            const auto name = GetProfilerThreadName(info);
            profiling::Profiler::Get().RegisterThread(name);
        }

        void SetCurrentThreadQoS(const ThreadInfo& info)
        {
#if SPARK_PLATFORM_MAC
            qos_class_t qosClass = QOS_CLASS_UTILITY;
            if (info.role == ThreadRole::Main || info.role == ThreadRole::RenderReserved)
            {
                qosClass = QOS_CLASS_USER_INTERACTIVE;
            }
            else if (info.coreType == CoreType::Performance)
            {
                qosClass = QOS_CLASS_USER_INITIATED;
            }
            pthread_set_qos_class_self_np(qosClass, 0);
#else
            static_cast<void>(info);
#endif
        }
    }

    thread_local size_t ThreadPool::s_CurrentThreadIndex = ThreadPool::InvalidThreadIndex;

    ThreadPool& ThreadPool::Get()
    {
        static ThreadPool instance;
        return instance;
    }

    void ThreadPool::Start(const size_t maxThreadCount)
    {
        std::lock_guard lifecycleLock(m_LifecycleMutex);
        if (m_Running.load(std::memory_order_acquire))
        {
            return;
        }

        const auto topology = GetCpuTopology();
        const size_t threadCount = maxThreadCount == 0
            ? topology.threadCount
            : std::min(maxThreadCount, topology.threadCount);
        const size_t actualThreadCount = std::max<size_t>(threadCount, 1);

        const auto makeThreadInfo = [&topology](const size_t index)
        {
            const auto role = index == MainThreadIndex
                ? ThreadRole::Main
                : index == RenderThreadIndex ? ThreadRole::RenderReserved : ThreadRole::EcsWorker;
            return ThreadInfo{ index, role, GetCoreType(topology, index) };
        };

        {
            std::lock_guard queueLock(m_QueueMutex);
            m_StopRequested = false;
            m_Jobs.clear();
            m_RenderJobs.clear();
            m_WorkerJobs.clear();
            m_WorkerJobs.resize(actualThreadCount > FirstEcsWorkerIndex
                ? actualThreadCount - FirstEcsWorkerIndex : 0);
        }
        m_ThreadCount.store(actualThreadCount, std::memory_order_release);
        m_EcsWorkerCount.store(actualThreadCount > FirstEcsWorkerIndex
            ? actualThreadCount - FirstEcsWorkerIndex : 0, std::memory_order_release);
        m_Running.store(true, std::memory_order_release);
        s_CurrentThreadIndex = MainThreadIndex;
        util::SetMainThread(std::this_thread::get_id());
        SetCurrentThreadQoS(makeThreadInfo(MainThreadIndex));
        RegisterProfilerThread(makeThreadInfo(MainThreadIndex));

        try
        {
            m_Workers.reserve(actualThreadCount - 1);
            for (size_t index = 1; index < actualThreadCount; ++index)
            {
                m_Workers.emplace_back([this, info = makeThreadInfo(index)]
                {
                    WorkerLoop(info);
                });
            }
        }
        catch (...)
        {
            {
                std::lock_guard queueLock(m_QueueMutex);
                m_StopRequested = true;
            }
            m_WorkAvailable.notify_all();
            for (auto& worker : m_Workers)
            {
                if (worker.joinable())
                {
                    worker.join();
                }
            }
            m_Workers.clear();
            m_Running.store(false, std::memory_order_release);
            m_ThreadCount.store(0, std::memory_order_release);
            m_EcsWorkerCount.store(0, std::memory_order_release);
            s_CurrentThreadIndex = InvalidThreadIndex;
            util::SetMainThread({});
            throw;
        }
    }

    void ThreadPool::Shutdown()
    {
        std::lock_guard lifecycleLock(m_LifecycleMutex);
        if (!m_Running.load(std::memory_order_acquire))
        {
            return;
        }

        {
            std::lock_guard queueLock(m_QueueMutex);
            m_StopRequested = true;
        }
        m_WorkAvailable.notify_all();
        for (auto& worker : m_Workers)
        {
            if (worker.joinable())
            {
                worker.join();
            }
        }
        m_Workers.clear();
        {
            std::lock_guard queueLock(m_QueueMutex);
            m_Jobs.clear();
            m_RenderJobs.clear();
            m_WorkerJobs.clear();
            m_StopRequested = false;
        }
        m_ThreadCount.store(0, std::memory_order_release);
        m_EcsWorkerCount.store(0, std::memory_order_release);
        m_Running.store(false, std::memory_order_release);
        s_CurrentThreadIndex = InvalidThreadIndex;
        util::SetMainThread({});
    }

    void ThreadPool::Enqueue(std::deque<Job>& queue, const JobGroupHandle& group, std::function<void()> job)
    {
        {
            std::unique_lock queueLock(m_QueueMutex);
            if (m_StopRequested)
            {
                queueLock.unlock();
                job();
                return;
            }
            queue.push_back({ group, std::move(job) });
        }
        m_WorkAvailable.notify_all();
    }

    bool ThreadPool::TryExecuteJob(const JobGroupHandle& group)
    {
        Job job;
        {
            std::lock_guard queueLock(m_QueueMutex);
            const auto jobIt = std::ranges::find_if(m_Jobs, [&group](const Job& queuedJob)
            {
                return queuedJob.group == group;
            });
            if (jobIt == m_Jobs.end())
            {
                return false;
            }
            job = std::move(*jobIt);
            m_Jobs.erase(jobIt);
        }
        job.function();
        return true;
    }

    void ThreadPool::Wait(const JobGroupHandle& group)
    {
        if (!group)
        {
            throw std::invalid_argument("ThreadPool::Wait requires a job group");
        }

        const bool canHelp = s_CurrentThreadIndex != InvalidThreadIndex && s_CurrentThreadIndex != RenderThreadIndex;
        while (canHelp && TryExecuteJob(group))
        {
        }

        {
            std::unique_lock waitLock(group->m_WaitMutex);
            group->m_Completed.wait(waitLock, [&group]
            {
                return group->m_Remaining.load(std::memory_order_acquire) == 0;
            });
        }

        std::exception_ptr exception;
        {
            std::lock_guard exceptionLock(group->m_ExceptionMutex);
            exception = group->m_Exception;
        }
        if (exception)
        {
            std::rethrow_exception(exception);
        }
    }

    void ThreadPool::WorkerLoop(const ThreadInfo& info)
    {
        s_CurrentThreadIndex = info.index;
        SetCurrentThreadQoS(info);
        RegisterProfilerThread(info);

        if (info.index == RenderThreadIndex)
        {
            while (true)
            {
                Job job;
                {
                    std::unique_lock queueLock(m_QueueMutex);
                    m_WorkAvailable.wait(queueLock, [this]
                    {
                        return m_StopRequested || !m_RenderJobs.empty();
                    });
                    if (m_StopRequested && m_RenderJobs.empty())
                    {
                        break;
                    }
                    job = std::move(m_RenderJobs.front());
                    m_RenderJobs.pop_front();
                }
                job.function();
            }
            s_CurrentThreadIndex = InvalidThreadIndex;
            return;
        }

        while (true)
        {
            Job job;
            {
                std::unique_lock queueLock(m_QueueMutex);
                auto& workerJobs = m_WorkerJobs[info.index - FirstEcsWorkerIndex];
                m_WorkAvailable.wait(queueLock, [this, &workerJobs]
                {
                    return m_StopRequested || !workerJobs.empty() || !m_Jobs.empty();
                });
                if (m_StopRequested && workerJobs.empty() && m_Jobs.empty())
                {
                    break;
                }

                auto& queue = workerJobs.empty() ? m_Jobs : workerJobs;
                job = std::move(queue.front());
                queue.pop_front();
            }
            job.function();
        }

        s_CurrentThreadIndex = InvalidThreadIndex;
    }
}