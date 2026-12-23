#pragma once

#include <cstddef>
#include <cstdint>

namespace se::net
{
    class Socket
    {
    public:
        Socket() = default;
        ~Socket() { Close(); }
        Socket(Socket&& other) noexcept;
        Socket& operator=(Socket&& other) noexcept;
        Socket(const Socket&) = delete;
        Socket& operator=(const Socket&) = delete;

        static Socket ConnectLocal(uint16_t port);
        static Socket ListenLocal(uint16_t port);

        bool IsOpen() const { return m_Handle != InvalidHandle; }
        Socket Accept() const;
        bool WaitReadable(int timeoutMilliseconds) const;
        bool SendAll(const void* data, size_t size) const;
        bool ReceiveAll(void* data, size_t size) const;
        void Close();

    private:
        static constexpr intptr_t InvalidHandle = -1;

        explicit Socket(const intptr_t handle) : m_Handle(handle) {}
        static Socket Create();
        void Configure() const;

        intptr_t m_Handle = InvalidHandle;
    };
}
