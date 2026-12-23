#include "spark.h"

#include "Socket.h"

#if !SPARK_PLATFORM_WINDOWS
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif

namespace se::net
{
    namespace
    {
        constexpr int StallTimeoutSeconds = 5;

#if SPARK_PLATFORM_WINDOWS
        using NativeSocket = SOCKET;

        void InitialiseSockets()
        {
            static const bool initialised = []
            {
                WSADATA data;
                return WSAStartup(MAKEWORD(2, 2), &data) == 0;
            }();
            static_cast<void>(initialised);
        }
#else
        using NativeSocket = int;

        void InitialiseSockets() {}
#endif

        NativeSocket Native(const intptr_t handle)
        {
            return static_cast<NativeSocket>(handle);
        }

        sockaddr_in LoopbackAddress(const uint16_t port)
        {
            sockaddr_in address = {};
            address.sin_family = AF_INET;
            address.sin_port = htons(port);
            address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            return address;
        }
    }

    Socket::Socket(Socket&& other) noexcept : m_Handle(std::exchange(other.m_Handle, InvalidHandle)) {}

    Socket& Socket::operator=(Socket&& other) noexcept
    {
        if (this != &other)
        {
            Close();
            m_Handle = std::exchange(other.m_Handle, InvalidHandle);
        }
        return *this;
    }

    Socket Socket::Create()
    {
        InitialiseSockets();
        return Socket(static_cast<intptr_t>(::socket(AF_INET, SOCK_STREAM, 0)));
    }

    void Socket::Configure() const
    {
#if SPARK_PLATFORM_WINDOWS
        const DWORD timeout = StallTimeoutSeconds * 1000;
#else
        const timeval timeout = { StallTimeoutSeconds, 0 };
#endif
        const auto* value = reinterpret_cast<const char*>(&timeout);
        ::setsockopt(Native(m_Handle), SOL_SOCKET, SO_RCVTIMEO, value, sizeof(timeout));
        ::setsockopt(Native(m_Handle), SOL_SOCKET, SO_SNDTIMEO, value, sizeof(timeout));
#ifdef SO_NOSIGPIPE
        const int enable = 1;
        ::setsockopt(Native(m_Handle), SOL_SOCKET, SO_NOSIGPIPE, &enable, sizeof(enable));
#endif
    }

    Socket Socket::ConnectLocal(const uint16_t port)
    {
        auto result = Create();
        if (!result.IsOpen())
        {
            return result;
        }

        result.Configure();
        const auto address = LoopbackAddress(port);
        if (::connect(Native(result.m_Handle), reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0)
        {
            result.Close();
        }
        return result;
    }

    Socket Socket::ListenLocal(const uint16_t port)
    {
        auto result = Create();
        if (!result.IsOpen())
        {
            return result;
        }

#if !SPARK_PLATFORM_WINDOWS
        const int enable = 1;
        ::setsockopt(Native(result.m_Handle), SOL_SOCKET, SO_REUSEADDR, &enable, sizeof(enable));
#endif
        const auto address = LoopbackAddress(port);
        if (::bind(Native(result.m_Handle), reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0 ||
            ::listen(Native(result.m_Handle), 1) != 0)
        {
            result.Close();
        }
        return result;
    }

    Socket Socket::Accept() const
    {
        auto result = Socket(static_cast<intptr_t>(::accept(Native(m_Handle), nullptr, nullptr)));
        if (result.IsOpen())
        {
            result.Configure();
        }
        return result;
    }

    bool Socket::WaitReadable(const int timeoutMilliseconds) const
    {
        fd_set readable;
        FD_ZERO(&readable);
        FD_SET(Native(m_Handle), &readable);
        timeval timeout = {};
        timeout.tv_sec = timeoutMilliseconds / 1000;
        timeout.tv_usec = (timeoutMilliseconds % 1000) * 1000;
        return ::select(static_cast<int>(m_Handle) + 1, &readable, nullptr, nullptr, &timeout) > 0;
    }

    bool Socket::SendAll(const void* data, size_t size) const
    {
#ifdef MSG_NOSIGNAL
        constexpr int flags = MSG_NOSIGNAL;
#else
        constexpr int flags = 0;
#endif
        const auto* bytes = static_cast<const char*>(data);
        while (size > 0)
        {
            const auto sent = ::send(Native(m_Handle), bytes, static_cast<int>(size), flags);
            if (sent <= 0)
            {
                return false;
            }
            bytes += sent;
            size -= static_cast<size_t>(sent);
        }
        return true;
    }

    bool Socket::ReceiveAll(void* data, size_t size) const
    {
        auto* bytes = static_cast<char*>(data);
        while (size > 0)
        {
            const auto received = ::recv(Native(m_Handle), bytes, static_cast<int>(size), 0);
            if (received <= 0)
            {
                return false;
            }
            bytes += received;
            size -= static_cast<size_t>(received);
        }
        return true;
    }

    void Socket::Close()
    {
        if (!IsOpen())
        {
            return;
        }
#if SPARK_PLATFORM_WINDOWS
        ::closesocket(Native(m_Handle));
#else
        ::close(Native(m_Handle));
#endif
        m_Handle = InvalidHandle;
    }
}
