#pragma once

#include "spark.h"
#include "engine/reflect/Class.h"

#include <cstring>
#include <span>

namespace se::net
{
    class Writer
    {
    public:
        template <typename T>
        void Value(const T& value)
        {
            static_assert(std::is_trivially_copyable_v<T>);
            Bytes(&value, sizeof(T));
        }

        void Bytes(const void* data, const size_t size)
        {
            const auto* bytes = static_cast<const std::byte*>(data);
            m_Data.insert(m_Data.end(), bytes, bytes + size);
        }

        void String(const std::string_view value)
        {
            Value(static_cast<uint32_t>(value.size()));
            Bytes(value.data(), value.size());
        }

        const std::vector<std::byte>& Data() const { return m_Data; }

    private:
        std::vector<std::byte> m_Data;
    };

    // Reads data from another process, so every read is bounds checked.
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

        size_t Remaining() const { return m_Data.size(); }

    private:
        std::span<const std::byte> m_Data;
    };

    // Both assume the two ends are the same build on machines with the same endianness.
    // Supports primitives, enums, strings, vectors and reflected classes made of these.
    bool WriteReflected(Writer& writer, reflect::Type* type, void* value);
    bool ReadReflected(Reader& reader, reflect::Type* type, void* value);
}
