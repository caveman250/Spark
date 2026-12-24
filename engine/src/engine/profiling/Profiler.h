#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <source_location>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <vector>

namespace se::profiling
{
    struct ProfileEvent
    {
        std::string name = {};
        uint64_t threadId = 0;
        size_t depth = 0;
        uint64_t startNanoseconds = 0;
        uint64_t endNanoseconds = 0;
    };

    struct ProfileFrame
    {
        size_t index = 0;
        uint64_t startNanoseconds = 0;
        uint64_t endNanoseconds = 0;
    };

    struct ProfileThread
    {
        uint64_t id = 0;
        std::string name = {};
    };

    struct ProfilerSnapshot
    {
        std::vector<ProfileEvent> events = {};
        std::vector<ProfileFrame> frames = {};
        std::vector<ProfileThread> threads = {};
        uint64_t durationNanoseconds = 0;
        bool completed = false;
    };

    struct CaptureCursor
    {
        uint64_t captureId = 0;
        size_t eventCount = 0;
        size_t frameCount = 0;
    };

    struct CaptureUpdate
    {
        uint64_t captureId = 0;
        bool recording = false;
        uint64_t durationNanoseconds = 0;
        size_t firstFrame = 0;
        std::vector<ProfileFrame> frames = {};
        std::vector<ProfileEvent> events = {};
        std::vector<ProfileThread> threads = {};
    };

    class Profiler
    {
    public:
        static Profiler& Get();

        void StartCapture();
        void StopCapture();
        bool IsRecording() const;
        ProfilerSnapshot GetSnapshot() const;
        CaptureUpdate ReadCapture(CaptureCursor& cursor) const;
        static std::vector<ProfileEvent> GetEventsForFrame(const ProfilerSnapshot& snapshot,
                                                           const ProfileFrame& frame);
        static std::optional<size_t> GetLatestFrameWithEvents(const ProfilerSnapshot& snapshot);

        void RegisterThread(std::string_view name);
        std::string GetCurrentThreadName();
        void BeginFrame();
        uint64_t BeginScope(std::string_view name);
        void EndScope() noexcept;
        void EndScope(uint64_t scopeId) noexcept;

    private:
        struct ActiveScope
        {
            uint64_t id = 0;
            std::string name = {};
            uint64_t threadId = 0;
            size_t depth = 0;
            uint64_t captureId = 0;
            uint64_t capturedStartNanoseconds = 0;
        };

        struct ThreadState
        {
            ProfileThread info = {};
            std::thread::id threadId = {};
        };

        static uint64_t NowNanoseconds();
        uint64_t EnsureLocked();
        void AddCaptureThread(const ProfileThread& thread);
        void AppendEventLocked(const ActiveScope& scope, uint64_t endNanoseconds);
        std::vector<ProfileEvent> CopyEventsLocked(size_t firstEvent) const;

        static constexpr size_t EventsPerChunk = 16384;

        mutable std::mutex m_Mutex;
        std::unordered_map<std::thread::id, uint64_t> m_ThreadIds = {};
        std::unordered_map<uint64_t, ActiveScope> m_ActiveScopes = {};
        std::vector<ThreadState> m_Threads = {};
        std::vector<ProfileThread> m_CaptureThreads = {};
        std::vector<std::vector<ProfileEvent>> m_EventChunks = {};
        size_t m_EventCount = 0;
        std::vector<ProfileFrame> m_Frames = {};
        uint64_t m_CaptureStartNanoseconds = 0;
        uint64_t m_CaptureId = 0;
        uint64_t m_NextScopeId = 1;
        uint64_t m_NextThreadId = 1;
        size_t m_NextFrameIndex = 0;
        std::atomic<bool> m_Recording = false;
        bool m_HasCapture = false;
    };

    class ScopedProfile
    {
    public:
        explicit ScopedProfile(std::string_view name) : m_ScopeId(Profiler::Get().BeginScope(name)) {}
        explicit ScopedProfile(const std::source_location& location)
            : ScopedProfile(location.function_name())
        {
        }
        ~ScopedProfile() { Profiler::Get().EndScope(m_ScopeId); }

        ScopedProfile(const ScopedProfile&) = delete;
        ScopedProfile& operator=(const ScopedProfile&) = delete;

    private:
        uint64_t m_ScopeId = 0;
    };
}

#define SPARK_PROFILE_DETAIL_JOIN_IMPL(a, b) a##b
#define SPARK_PROFILE_DETAIL_JOIN(a, b) SPARK_PROFILE_DETAIL_JOIN_IMPL(a, b)
#define SPARK_PROFILE_SCOPE(name) ::se::profiling::ScopedProfile SPARK_PROFILE_DETAIL_JOIN(_sparkProfileScope_, __LINE__)(name)
#define SPARK_PROFILE_FUNCTION() ::se::profiling::ScopedProfile SPARK_PROFILE_DETAIL_JOIN(_sparkProfileFunction_, __LINE__)(std::source_location::current());
#define SPARK_PROFILE_BEGIN_BLOCK(name) ::se::profiling::ScopedProfile SPARK_PROFILE_DETAIL_JOIN(_sparkProfileBlock_, __LINE__)(name);
#define SPARK_PROFILE_END_BLOCK ::se::profiling::Profiler::Get().EndScope();