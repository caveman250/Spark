#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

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
        static Socket Connect(const std::string& address, uint16_t port, int timeoutMilliseconds);
        static Socket Listen(const std::string& address, uint16_t port);

        bool IsOpen() const { return m_Handle != InvalidHandle; }
        Socket Accept() const;
        bool WaitReadable(int timeoutMilliseconds) const;
        bool SendAll(const void* data, size_t size) const;
        bool ReceiveAll(void* data, size_t size) const;
        void SetNonBlocking() const;
        // Both return the number of bytes transferred, 0 if the call would block, or -1 if the connection is gone.
        intptr_t SendSome(const void* data, size_t size) const;
        intptr_t ReceiveSome(void* data, size_t size) const;
        void Close();

    private:
        static constexpr intptr_t InvalidHandle = -1;

        explicit Socket(const intptr_t handle) : m_Handle(handle) {}
        static Socket Create();
        void Configure() const;

        intptr_t m_Handle = InvalidHandle;
    };
}
