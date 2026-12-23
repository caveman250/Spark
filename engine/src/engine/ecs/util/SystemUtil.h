#pragma once

#include "spark.h"
#include "engine/ecs/SystemUpdateData.h"
#include "engine/ecs/UpdateMode.h"
#include "engine/threads/ThreadPool.h"

#include <algorithm>
#include <functional>
#include <utility>

namespace se::ecs
{
    class SystemUpdateData;
}

namespace se::ecs::util
{
    template <typename Func>
    void ParallelForEachIndex(const size_t count, Func&& func)
    {
        if (count == 0)
        {
            return;
        }

        auto& threadPool = threads::ThreadPool::Get();
        const auto jobCount = std::min(count, threadPool.GetEcsThreadCount());
        const auto baseChunkSize = count / jobCount;
        const auto largerChunkCount = count % jobCount;
        auto group = threadPool.CreateJobGroup();
        for (size_t jobIndex = 0; jobIndex < jobCount; ++jobIndex)
        {
            const auto chunkBegin = jobIndex * baseChunkSize + std::min(jobIndex, largerChunkCount);
            const auto chunkEnd = chunkBegin + baseChunkSize + (jobIndex < largerChunkCount ? 1 : 0);
            threadPool.Submit(group, [&func, chunkBegin, chunkEnd]
            {
                SPARK_PROFILE_SCOPE("ForEachEntity job");
                for (size_t index = chunkBegin; index < chunkEnd; ++index)
                {
                    std::invoke(func, index);
                }
            });
        }
        threadPool.Wait(group);
    }

    template <typename Func>
    void ParallelForEachEntity(const SystemUpdateData& data, Func&& func)
    {
        ParallelForEachIndex(data.GetEntities().size(), std::forward<Func>(func));
    }
}
