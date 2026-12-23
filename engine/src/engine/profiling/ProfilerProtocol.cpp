#include "spark.h"

#include "ProfilerProtocol.h"

#include <cstring>

namespace se::profiling::protocol
{
    namespace
    {
        constexpr uint32_t Magic = 0x13371234;
        constexpr uint32_t MaxPayloadSize = 512 * 1024 * 1024;

        struct Header
        {
            MessageType type;
            uint32_t size;
        };

        class Writer
        {
        public:
            template <typename T>
            void Value(const T& value)
            {
                static_assert(std::is_trivially_copyable_v<T>);
                Bytes(&value, sizeof(T));
            }

            void String(const std::string& value)
            {
                Value(static_cast<uint32_t>(value.size()));
                Bytes(value.data(), value.size());
            }

            std::vector<std::byte> Take() { return std::move(m_Data); }

        private:
            void Bytes(const void* data, const size_t size)
            {
                const auto* bytes = static_cast<const std::byte*>(data);
                m_Data.insert(m_Data.end(), bytes, bytes + size);
            }

            std::vector<std::byte> m_Data;
        };

        class Reader
        {
        public:
            explicit Reader(const std::span<const std::byte> data) : m_Data(data) {}

            template <typename T>
            bool Value(T& value)
            {
                static_assert(std::is_trivially_copyable_v<T>);
                return Bytes(&value, sizeof(T));
            }

            bool String(std::string& value)
            {
                uint32_t size = 0;
                if (!Value(size) || size > m_Data.size())
                {
                    return false;
                }
                value.resize(size);
                return Bytes(value.data(), size);
            }

            bool Count(uint32_t& count)
            {
                return Value(count) && count <= m_Data.size();
            }

        private:
            bool Bytes(void* data, const size_t size)
            {
                if (size > m_Data.size())
                {
                    return false;
                }
                std::memcpy(data, m_Data.data(), size);
                m_Data = m_Data.subspan(size);
                return true;
            }

            std::span<const std::byte> m_Data;
        };
    }

    bool WriteMessage(const net::Socket& socket, const MessageType type, const std::span<const std::byte> payload)
    {
        const Header header = { type, static_cast<uint32_t>(payload.size()) };
        return socket.SendAll(&header, sizeof(header)) &&
               (payload.empty() || socket.SendAll(payload.data(), payload.size()));
    }

    bool ReadMessage(const net::Socket& socket, Message& message)
    {
        Header header = {};
        if (!socket.ReceiveAll(&header, sizeof(header)) || header.size > MaxPayloadSize)
        {
            return false;
        }
        message.type = header.type;
        message.payload.resize(header.size);
        return header.size == 0 || socket.ReceiveAll(message.payload.data(), header.size);
    }

    std::vector<std::byte> EncodeHello()
    {
        Writer writer;
        writer.Value(Magic);
        writer.Value(Version);
        return writer.Take();
    }

    bool IsValidHello(const Message& message)
    {
        Reader reader(message.payload);
        uint32_t magic = 0;
        uint32_t version = 0;
        return message.type == MessageType::Hello &&
               reader.Value(magic) && magic == Magic &&
               reader.Value(version) && version == Version;
    }

    std::vector<std::byte> EncodeCaptureUpdate(const CaptureUpdate& update)
    {
        Writer writer;
        writer.Value(update.captureId);
        writer.Value(update.recording);
        writer.Value(update.durationNanoseconds);
        writer.Value(static_cast<uint64_t>(update.firstFrame));

        writer.Value(static_cast<uint32_t>(update.frames.size()));
        for (const auto& frame : update.frames)
        {
            writer.Value(static_cast<uint64_t>(frame.index));
            writer.Value(frame.startNanoseconds);
            writer.Value(frame.endNanoseconds);
        }

        writer.Value(static_cast<uint32_t>(update.events.size()));
        for (const auto& event : update.events)
        {
            writer.String(event.name);
            writer.Value(event.threadId);
            writer.Value(static_cast<uint64_t>(event.depth));
            writer.Value(event.startNanoseconds);
            writer.Value(event.endNanoseconds);
        }

        writer.Value(static_cast<uint32_t>(update.threads.size()));
        for (const auto& thread : update.threads)
        {
            writer.Value(thread.id);
            writer.String(thread.name);
        }
        return writer.Take();
    }

    bool DecodeCaptureUpdate(const std::span<const std::byte> payload, CaptureUpdate& update)
    {
        Reader reader(payload);
        uint64_t firstFrame = 0;
        uint32_t count = 0;
        if (!reader.Value(update.captureId) || !reader.Value(update.recording) ||
            !reader.Value(update.durationNanoseconds) || !reader.Value(firstFrame) || !reader.Count(count))
        {
            return false;
        }
        update.firstFrame = static_cast<size_t>(firstFrame);

        update.frames.resize(count);
        for (auto& frame : update.frames)
        {
            uint64_t index = 0;
            if (!reader.Value(index) || !reader.Value(frame.startNanoseconds) || !reader.Value(frame.endNanoseconds))
            {
                return false;
            }
            frame.index = static_cast<size_t>(index);
        }

        if (!reader.Count(count))
        {
            return false;
        }
        update.events.resize(count);
        for (auto& event : update.events)
        {
            uint64_t depth = 0;
            if (!reader.String(event.name) || !reader.Value(event.threadId) || !reader.Value(depth) ||
                !reader.Value(event.startNanoseconds) || !reader.Value(event.endNanoseconds))
            {
                return false;
            }
            event.depth = static_cast<size_t>(depth);
        }

        if (!reader.Count(count))
        {
            return false;
        }
        update.threads.resize(count);
        for (auto& thread : update.threads)
        {
            if (!reader.Value(thread.id) || !reader.String(thread.name))
            {
                return false;
            }
        }
        return true;
    }
}
