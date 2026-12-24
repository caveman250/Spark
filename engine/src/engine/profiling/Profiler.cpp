#include "Profiler.h"

#include <algorithm>
#include <chrono>
#include <utility>

namespace se::profiling
{
    thread_local std::vector<uint64_t> s_ScopeStack;

    Profiler& Profiler::Get()
    {
        static Profiler profiler;
        return profiler;
    }

    uint64_t Profiler::NowNanoseconds()
    {
        return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count());
    }

    uint64_t Profiler::EnsureLocked()
    {
        const auto currentThread = std::this_thread::get_id();
        if (const auto it = m_ThreadIds.find(currentThread); it != m_ThreadIds.end())
        {
            return it->second;
        }

        const auto threadId = m_NextThreadId++;
        ProfileThread thread = { threadId, "Thread " + std::to_string(threadId - 1) + " (Unknown)" };
        m_ThreadIds.emplace(currentThread, threadId);
        m_Threads.push_back({ thread, currentThread });
        if (m_Recording.load(std::memory_order_relaxed))
        {
            AddCaptureThread(thread);
        }
        return threadId;
    }

    void Profiler::AddCaptureThread(const ProfileThread& thread)
    {
        const auto it = std::ranges::find(m_CaptureThreads, thread.id, &ProfileThread::id);
        if (it == m_CaptureThreads.end())
        {
            m_CaptureThreads.push_back(thread);
        }
        else
        {
            *it = thread;
        }
    }

    void Profiler::RegisterThread(const std::string_view name)
    {
        std::lock_guard lock(m_Mutex);
        const auto threadId = EnsureLocked();
        const auto thread = std::ranges::find(m_Threads, threadId, [](const ThreadState& state)
        {
            return state.info.id;
        });

        if (thread == m_Threads.end())
        {
            return;
        }

        thread->info.name = name;
        if (m_Recording.load(std::memory_order_relaxed))
        {
            AddCaptureThread(thread->info);
        }
    }

    std::string Profiler::GetCurrentThreadName()
    {
        std::lock_guard lock(m_Mutex);
        const auto threadId = EnsureLocked();
        const auto thread = std::ranges::find(m_Threads, threadId, [](const ThreadState& state)
        {
            return state.info.id;
        });
        return thread == m_Threads.end() ? std::string{} : thread->info.name;
    }

    void Profiler::StartCapture()
    {
        std::lock_guard lock(m_Mutex);
        if (m_Recording.load(std::memory_order_acquire))
        {
            return;
        }

        const auto now = NowNanoseconds();

        ++m_CaptureId;
        m_CaptureStartNanoseconds = now;
        m_EventChunks.clear();
        m_EventCount = 0;
        m_Frames.clear();
        m_CaptureThreads.clear();
        for (const auto& thread : m_Threads)
        {
            AddCaptureThread(thread.info);
        }

        m_HasCapture = false;
        m_NextFrameIndex = 0;
        m_Frames.push_back({ m_NextFrameIndex, 0, 0 });
        for (auto& [_, scope] : m_ActiveScopes)
        {
            scope.captureId = m_CaptureId;
            scope.capturedStartNanoseconds = 0;
        }
        m_Recording.store(true, std::memory_order_release);
    }

    void Profiler::AppendEventLocked(const ActiveScope& scope, const uint64_t endNanoseconds)
    {
        if (m_EventCount % EventsPerChunk == 0)
        {
            m_EventChunks.emplace_back().reserve(EventsPerChunk);
        }
        m_EventChunks.back().push_back({scope.name,
            scope.threadId,
            scope.depth,
            scope.capturedStartNanoseconds,
            std::max(scope.capturedStartNanoseconds, endNanoseconds)
        });
        ++m_EventCount;
    }

    std::vector<ProfileEvent> Profiler::CopyEventsLocked(const size_t firstEvent) const
    {
        std::vector<ProfileEvent> events;
        events.reserve(m_EventCount - firstEvent);
        for (size_t i = firstEvent; i < m_EventCount; ++i)
        {
            events.push_back(m_EventChunks[i / EventsPerChunk][i % EventsPerChunk]);
        }
        return events;
    }

    void Profiler::StopCapture()
    {
        std::lock_guard lock(m_Mutex);
        if (!m_Recording.load(std::memory_order_acquire))
        {
            return;
        }

        const auto now = NowNanoseconds();

        const auto elapsed = now - m_CaptureStartNanoseconds;
        for (auto& [_, scope] : m_ActiveScopes)
        {
            if (scope.captureId == m_CaptureId)
            {
                AppendEventLocked(scope, elapsed);
                scope.captureId = 0;
            }
        }
        if (!m_Frames.empty())
        {
            m_Frames.back().endNanoseconds = std::max(m_Frames.back().startNanoseconds, elapsed);
        }
        m_Recording.store(false, std::memory_order_release);
        m_HasCapture = true;
    }

    bool Profiler::IsRecording() const
    {
        return m_Recording.load(std::memory_order_acquire);
    }

    ProfilerSnapshot Profiler::GetSnapshot() const
    {
        std::lock_guard lock(m_Mutex);
        const auto recording = m_Recording.load(std::memory_order_acquire);
        const auto now = recording ? NowNanoseconds() : m_CaptureStartNanoseconds;
        return {
            CopyEventsLocked(0),
            m_Frames,
            m_CaptureThreads,
            recording ? now - m_CaptureStartNanoseconds :
                (m_HasCapture ? (m_Frames.empty() ? 0 : m_Frames.back().endNanoseconds) : 0),
            m_HasCapture && !recording
        };
    }

    CaptureUpdate Profiler::ReadCapture(CaptureCursor& cursor) const
    {
        std::lock_guard lock(m_Mutex);
        if (cursor.captureId != m_CaptureId)
        {
            cursor = { m_CaptureId, 0, 0 };
        }

        CaptureUpdate update;
        update.captureId = m_CaptureId;
        update.recording = m_Recording.load(std::memory_order_acquire);
        update.durationNanoseconds = update.recording ? NowNanoseconds() - m_CaptureStartNanoseconds
            : (m_Frames.empty() ? 0 : m_Frames.back().endNanoseconds);
        update.firstFrame = cursor.frameCount > 0 ? cursor.frameCount - 1 : 0;
        update.frames.assign(m_Frames.begin() + update.firstFrame, m_Frames.end());
        update.events = CopyEventsLocked(cursor.eventCount);
        update.threads = m_CaptureThreads;

        cursor.eventCount = m_EventCount;
        cursor.frameCount = m_Frames.size();
        return update;
    }

    std::vector<ProfileEvent> Profiler::GetEventsForFrame(const ProfilerSnapshot& snapshot,
                                                          const ProfileFrame& frame)
    {
        std::vector<ProfileEvent> clippedEvents;
        for (const auto& event : snapshot.events)
        {
            const auto start = std::max(event.startNanoseconds, frame.startNanoseconds);
            const auto end = std::min(event.endNanoseconds, frame.endNanoseconds);
            if (start < end)
            {
                auto clippedEvent = event;
                clippedEvent.startNanoseconds = start;
                clippedEvent.endNanoseconds = end;
                clippedEvents.push_back(std::move(clippedEvent));
            }
        }
        return clippedEvents;
    }

    std::optional<size_t> Profiler::GetLatestFrameWithEvents(const ProfilerSnapshot& snapshot)
    {
        for (size_t frameIndex = snapshot.frames.size(); frameIndex > 0; --frameIndex)
        {
            if (!GetEventsForFrame(snapshot, snapshot.frames[frameIndex - 1]).empty())
            {
                return frameIndex - 1;
            }
        }
        return std::nullopt;
    }

    void Profiler::BeginFrame()
    {
        if (!m_Recording.load(std::memory_order_acquire))
        {
            return;
        }
        std::lock_guard lock(m_Mutex);
        if (!m_Recording.load(std::memory_order_relaxed))
        {
            return;
        }
        ++m_NextFrameIndex;

        const auto now = NowNanoseconds();
        const auto elapsed = now > m_CaptureStartNanoseconds ? now - m_CaptureStartNanoseconds : 0;
        if (!m_Frames.empty())
        {
            m_Frames.back().endNanoseconds = std::max(m_Frames.back().startNanoseconds, elapsed);
        }
        m_Frames.push_back({ m_NextFrameIndex, elapsed, elapsed });
    }

    uint64_t Profiler::BeginScope(const std::string_view name)
    {
        if (!m_Recording.load(std::memory_order_acquire))
        {
            return 0;
        }
        std::lock_guard lock(m_Mutex);
        if (!m_Recording.load(std::memory_order_relaxed))
        {
            return 0;
        }
        const auto now = NowNanoseconds();
        const auto threadId = EnsureLocked();
        const auto scopeId = m_NextScopeId++;
        const auto depth = s_ScopeStack.size();
        const auto capturedStart = now - m_CaptureStartNanoseconds;
        ActiveScope scope = {
            scopeId,
            std::string(name),
            threadId,
            depth,
            m_CaptureId,
            capturedStart
        };
        m_ActiveScopes.emplace(scopeId, std::move(scope));
        s_ScopeStack.push_back(scopeId);
        return scopeId;
    }

    void Profiler::EndScope() noexcept
    {
        if (s_ScopeStack.empty())
        {
            return;
        }

        const auto scopeId = s_ScopeStack.back();
        EndScope(scopeId);
    }

    void Profiler::EndScope(const uint64_t scopeId) noexcept
    {
        if (scopeId == 0)
        {
            return;
        }

        std::lock_guard lock(m_Mutex);
        if (const auto stackIt = std::ranges::find(s_ScopeStack, scopeId); stackIt != s_ScopeStack.end())
        {
            s_ScopeStack.erase(stackIt);
        }

        const auto it = m_ActiveScopes.find(scopeId);
        if (it == m_ActiveScopes.end())
        {
            return;
        }

        const auto now = NowNanoseconds();
        if (m_Recording.load(std::memory_order_relaxed) && it->second.captureId == m_CaptureId)
        {
            const auto elapsed = now > m_CaptureStartNanoseconds ? now - m_CaptureStartNanoseconds : 0;
            AppendEventLocked(it->second, elapsed);
        }
        m_ActiveScopes.erase(it);
    }
}