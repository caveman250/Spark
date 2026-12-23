#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/net/Socket.h"
#include "engine/profiling/Profiler.h"

namespace se::profiling::protocol
{
    constexpr uint16_t Port = 12345;
    constexpr uint32_t Version = 1;

    enum class MessageType : uint32_t
    {
        Hello,
        StartCapture,
        StopCapture,
        CaptureData
    };

    struct Message
    {
        MessageType type = MessageType::Hello;
        std::vector<std::byte> payload = {};
    };

    bool WriteMessage(const net::Socket& socket, MessageType type, std::span<const std::byte> payload = {});
    bool ReadMessage(const net::Socket& socket, Message& message);

    std::vector<std::byte> EncodeHello();
    bool IsValidHello(const Message& message);

    std::vector<std::byte> EncodeCaptureUpdate(const CaptureUpdate& update);
    bool DecodeCaptureUpdate(std::span<const std::byte> payload, CaptureUpdate& update);
}
