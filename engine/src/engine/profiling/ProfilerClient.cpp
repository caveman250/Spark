#include "spark.h"

#include "ProfilerClient.h"

#include "engine/profiling/ProfilerProtocol.h"

namespace se::profiling
{
    namespace
    {
        constexpr int SendIntervalMilliseconds = 16;
    }

    void ProfilerClient::Start(const uint16_t port)
    {
        if (m_Thread.joinable())
        {
            return;
        }
        m_StopRequested = false;
        m_Thread = std::thread([this, port] { Run(port); });
    }

    void ProfilerClient::Stop()
    {
        m_StopRequested = true;
        if (m_Thread.joinable())
        {
            m_Thread.join();
        }
    }

    void ProfilerClient::Run(const uint16_t port)
    {
        const auto socket = net::Socket::ConnectLocal(port);
        if (!socket.IsOpen() || !protocol::WriteMessage(socket, protocol::MessageType::Hello, protocol::EncodeHello()))
        {
            return;
        }

        auto& profiler = Profiler::Get();
        CaptureCursor cursor;
        protocol::Message message;
        bool streaming = false;
        bool startedByProfiler = false;
        while (!m_StopRequested)
        {
            if (socket.WaitReadable(SendIntervalMilliseconds))
            {
                if (!protocol::ReadMessage(socket, message))
                {
                    break;
                }
                if (message.type == protocol::MessageType::StartCapture)
                {
                    profiler.StartCapture();
                    startedByProfiler = true;
                }
                else if (message.type == protocol::MessageType::StopCapture)
                {
                    profiler.StopCapture();
                }
            }

            if (profiler.IsRecording() || streaming)
            {
                const auto update = profiler.ReadCapture(cursor);
                if (!protocol::WriteMessage(socket, protocol::MessageType::CaptureData, protocol::EncodeCaptureUpdate(update)))
                {
                    break;
                }
                streaming = update.recording;
            }
        }

        if (startedByProfiler)
        {
            profiler.StopCapture();
        }
    }
}
