#include "RemoteCaptureSource.h"

#include <chrono>
#include <format>
#include <utility>

namespace se::editor::ui::profiler
{
    namespace protocol = profiling::protocol;

    namespace
    {
        constexpr int PollMilliseconds = 16;
        constexpr auto ListenRetryDelay = std::chrono::milliseconds(500);
    }

    RemoteCaptureSource::RemoteCaptureSource()
    {
        m_Thread = std::thread([this] { Listen(); });
    }

    RemoteCaptureSource::~RemoteCaptureSource()
    {
        m_StopRequested = true;
        m_Thread.join();
    }

    bool RemoteCaptureSource::IsConnected() const
    {
        std::lock_guard lock(m_Mutex);
        return m_Connected;
    }

    std::string RemoteCaptureSource::GetStatus() const
    {
        std::lock_guard lock(m_Mutex);
        if (!m_Listening)
        {
            return std::format("Port {} is unavailable - is another profiler running?", protocol::Port);
        }
        if (!m_Connected)
        {
            return std::format("No game connected - listening on port {}", protocol::Port);
        }
        return m_Recording ? "Game connected - collecting data" : "Game connected - not collecting data";
    }

    void RemoteCaptureSource::Start()
    {
        std::lock_guard lock(m_Mutex);
        if (!m_Connected)
        {
            return;
        }
        m_PendingCommand = protocol::MessageType::StartCapture;
        m_Snapshot = {};
        m_CaptureId = 0;
        m_Recording = true;
    }

    void RemoteCaptureSource::Stop()
    {
        std::lock_guard lock(m_Mutex);
        if (m_Connected)
        {
            m_PendingCommand = protocol::MessageType::StopCapture;
        }
    }

    bool RemoteCaptureSource::IsRecording() const
    {
        std::lock_guard lock(m_Mutex);
        return m_Recording;
    }

    profiling::ProfilerSnapshot RemoteCaptureSource::GetSnapshot() const
    {
        std::lock_guard lock(m_Mutex);
        auto snapshot = m_Snapshot;
        snapshot.completed = !m_Recording && !snapshot.frames.empty();
        return snapshot;
    }

    void RemoteCaptureSource::Listen()
    {
        net::Socket listener;
        while (!m_StopRequested)
        {
            if (!listener.IsOpen())
            {
                listener = net::Socket::ListenLocal(protocol::Port);
                {
                    std::lock_guard lock(m_Mutex);
                    m_Listening = listener.IsOpen();
                }
                if (!listener.IsOpen())
                {
                    std::this_thread::sleep_for(ListenRetryDelay);
                    continue;
                }
            }

            if (!listener.WaitReadable(PollMilliseconds))
            {
                continue;
            }

            const auto client = listener.Accept();
            protocol::Message hello;
            if (client.IsOpen() && protocol::ReadMessage(client, hello) && protocol::IsValidHello(hello))
            {
                Serve(client);
            }
        }
    }

    void RemoteCaptureSource::Serve(const net::Socket& client)
    {
        {
            std::lock_guard lock(m_Mutex);
            m_Connected = true;
            m_PendingCommand.reset();
            m_CaptureId = 0;
        }

        protocol::Message message;
        profiling::CaptureUpdate update;
        while (!m_StopRequested)
        {
            std::optional<protocol::MessageType> command;
            {
                std::lock_guard lock(m_Mutex);
                command = std::exchange(m_PendingCommand, std::nullopt);
            }
            if (command && !protocol::WriteMessage(client, *command))
            {
                break;
            }

            if (!client.WaitReadable(PollMilliseconds))
            {
                continue;
            }
            if (!protocol::ReadMessage(client, message))
            {
                break;
            }
            if (message.type == protocol::MessageType::CaptureData)
            {
                if (!protocol::DecodeCaptureUpdate(message.payload, update))
                {
                    break;
                }
                Apply(std::move(update));
            }
        }

        std::lock_guard lock(m_Mutex);
        m_Connected = false;
        m_Recording = false;
    }

    void RemoteCaptureSource::Apply(profiling::CaptureUpdate&& update)
    {
        std::lock_guard lock(m_Mutex);
        if (update.captureId != m_CaptureId)
        {
            m_CaptureId = update.captureId;
            m_Snapshot = {};
        }
        if (update.firstFrame > m_Snapshot.frames.size())
        {
            return;
        }

        m_Snapshot.frames.resize(update.firstFrame);
        m_Snapshot.frames.insert(m_Snapshot.frames.end(), update.frames.begin(), update.frames.end());
        m_Snapshot.events.insert(m_Snapshot.events.end(),
                                 std::make_move_iterator(update.events.begin()),
                                 std::make_move_iterator(update.events.end()));
        m_Snapshot.threads = std::move(update.threads);
        m_Snapshot.durationNanoseconds = update.durationNanoseconds;
        m_Recording = update.recording;
    }
}
