#pragma once

#include "spark.h"

#include <atomic>
#include <condition_variable>
#include <deque>
#include <exception>
#include <functional>
#include <limits>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace se::threads
{
    struct ThreadInfo;

    class ThreadPool
    {
    public:
        class JobGroup
        {
        private:
            friend class ThreadPool;

            std::atomic<size_t> m_Remaining = 0;
            std::mutex m_WaitMutex;
            std::condition_variable m_Completed;
            std::mutex m_ExceptionMutex;
            std::exception_ptr m_Exception;
        };

        using JobGroupHandle = std::shared_ptr<JobGroup>;

        static ThreadPool& Get();

        void Start(size_t maxThreadCount = 0);
        void Shutdown();

        size_t GetEcsThreadCount() const { return GetEcsWorkerCount() + 1; }

        JobGroupHandle CreateJobGroup() const
        {
            return std::make_shared<JobGroup>();
        }

        template <typename Func>
        void Submit(const JobGroupHandle& group, Func&& func)
        {
            if (!group)
            {
                throw std::invalid_argument("ThreadPool::Submit requires a job group");
            }

            auto job = MakeJob(group, std::forward<Func>(func));
            if (!IsRunning() || GetEcsWorkerCount() == 0 || s_CurrentThreadIndex == RenderThreadIndex)
            {
                job();
                return;
            }

            Enqueue(m_Jobs, group, std::move(job));
        }

        template <typename Func>
        void SubmitToEcsWorker(const JobGroupHandle& group, const size_t workerIndex, Func&& func)
        {
            if (!group)
            {
                throw std::invalid_argument("ThreadPool::SubmitToEcsWorker requires a job group");
            }

            auto job = MakeJob(group, std::forward<Func>(func));
            if (!IsRunning() || GetEcsWorkerCount() == 0 || s_CurrentThreadIndex == RenderThreadIndex)
            {
                job();
                return;
            }

            Enqueue(m_WorkerJobs[workerIndex % m_WorkerJobs.size()], group, std::move(job));
        }

        template <typename Func>
        void RunInline(const JobGroupHandle& group, Func&& func)
        {
            if (!group)
            {
                throw std::invalid_argument("ThreadPool::RunInline requires a job group");
            }

            MakeJob(group, std::forward<Func>(func))();
        }

        template <typename Func>
        void SubmitRender(const JobGroupHandle& group, Func&& func)
        {
            if (!group)
            {
                throw std::invalid_argument("ThreadPool::SubmitRender requires a job group");
            }

            auto job = MakeJob(group, std::forward<Func>(func));
            if (!IsRunning() || GetThreadCount() <= RenderThreadIndex || s_CurrentThreadIndex == RenderThreadIndex)
            {
                job();
                return;
            }

            Enqueue(m_RenderJobs, group, std::move(job));
        }

        void Wait(const JobGroupHandle& group);

    private:
        struct Job
        {
            JobGroupHandle group;
            std::function<void()> function;
        };

        static constexpr size_t MainThreadIndex = 0;
        static constexpr size_t RenderThreadIndex = 1;
        static constexpr size_t FirstEcsWorkerIndex = 2;
        static constexpr size_t InvalidThreadIndex = std::numeric_limits<size_t>::max();
        static thread_local size_t s_CurrentThreadIndex;

        ThreadPool() = default;
        ThreadPool(const ThreadPool&) = delete;
        ThreadPool& operator=(const ThreadPool&) = delete;

        bool IsRunning() const { return m_Running.load(std::memory_order_acquire); }
        size_t GetThreadCount() const { return m_ThreadCount.load(std::memory_order_acquire); }
        size_t GetEcsWorkerCount() const { return m_EcsWorkerCount.load(std::memory_order_acquire); }

        template <typename Func>
        static auto MakeJob(const JobGroupHandle& group, Func&& func)
        {
            {
                std::lock_guard waitLock(group->m_WaitMutex);
                group->m_Remaining.fetch_add(1, std::memory_order_relaxed);
            }

            return [group, task = std::decay_t<Func>(std::forward<Func>(func))]() mutable
            {
                try
                {
                    std::invoke(task);
                }
                catch (...)
                {
                    std::lock_guard exceptionLock(group->m_ExceptionMutex);
                    if (!group->m_Exception)
                    {
                        group->m_Exception = std::current_exception();
                    }
                }

                bool completed = false;
                {
                    std::lock_guard waitLock(group->m_WaitMutex);
                    completed = group->m_Remaining.fetch_sub(1, std::memory_order_release) == 1;
                }
                if (completed)
                {
                    group->m_Completed.notify_all();
                }
            };
        }

        void Enqueue(std::deque<Job>& queue, const JobGroupHandle& group, std::function<void()> job);
        bool TryExecuteJob(const JobGroupHandle& group);
        void WorkerLoop(const ThreadInfo& info);

        std::atomic<size_t> m_ThreadCount = 0;
        std::atomic<size_t> m_EcsWorkerCount = 0;
        std::atomic<bool> m_Running = false;
        std::mutex m_LifecycleMutex;

        std::mutex m_QueueMutex;
        std::condition_variable m_WorkAvailable;
        std::deque<Job> m_Jobs;
        std::deque<Job> m_RenderJobs;
        std::vector<std::deque<Job>> m_WorkerJobs;
        std::vector<std::thread> m_Workers;
        bool m_StopRequested = false;
    };
}