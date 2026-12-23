#pragma once

#include <atomic>
#include <mutex>
#include <optional>
#include <thread>

#include "CaptureSource.h"
#include "engine/net/Socket.h"
#include "engine/profiling/ProfilerProtocol.h"

namespace se::editor::ui::profiler
{
    class RemoteCaptureSource final : public CaptureSource
    {
    public:
        RemoteCaptureSource();
        ~RemoteCaptureSource() override;

        bool IsConnected() const override;
        std::string GetStatus() const override;
        void Start() override;
        void Stop() override;
        bool IsRecording() const override;
        profiling::ProfilerSnapshot GetSnapshot() const override;

    private:
        void Listen();
        void Serve(const net::Socket& client);
        void Apply(profiling::CaptureUpdate&& update);

        mutable std::mutex m_Mutex;
        profiling::ProfilerSnapshot m_Snapshot;
        std::optional<profiling::protocol::MessageType> m_PendingCommand;
        uint64_t m_CaptureId = 0;
        bool m_Listening = true;
        bool m_Connected = false;
        bool m_Recording = false;

        std::atomic<bool> m_StopRequested = false;
        std::thread m_Thread;
    };
}
