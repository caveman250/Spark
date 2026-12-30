#include "spark.h"

#include "NetSerialization.h"

#include "engine/reflect/Reflect.h"
#include "engine/string/Symbol.h"

namespace se::net
{
    namespace
    {
        bool IsFixedSize(const asset::binary::Type type)
        {
            using enum asset::binary::Type;
            switch (type)
            {
                case Bool:
                case Int8:
                case Uint8:
                case Int16:
                case Uint16:
                case Int32:
                case Uint32:
                case Int64:
                case Uint64:
                case Float:
                case Double:
                    return true;
                default:
                    return false;
            }
        }

        bool IsSentField(const reflect::Class::Member& member)
        {
            return member.serialized || member.replicated;
        }
    }

    bool WriteReflected(Writer& writer, reflect::Type* type, void* value)
    {
        if (type->IsEnum())
        {
            const auto* enumType = static_cast<reflect::EnumBase*>(type);
            writer.Value(static_cast<uint32_t>(enumType->GetIndexForValue(value)));
            return true;
        }

        if (type->IsClass())
        {
            for (const auto& member : static_cast<reflect::Class*>(type)->members)
            {
                if (IsSentField(member) && !WriteReflected(writer, member.type, member.get(value)))
                {
                    return false;
                }
            }
            return true;
        }

        if (type->IsContainer())
        {
            const auto* container = static_cast<reflect::Type_Container*>(type);
            if (container->GetContainerTypeName() != "std::vector<>")
            {
                return false;
            }
            const auto count = static_cast<uint32_t>(container->GetNumContainedElements(value));
            auto* itemType = container->GetContainedValueType(nullptr);
            writer.Value(count);
            for (uint32_t i = 0; i < count; ++i)
            {
                if (!WriteReflected(writer, itemType, container->GetContainedValueByIndex(value, i)))
                {
                    return false;
                }
            }
            return true;
        }

        if (type == reflect::TypeResolver<std::string>::Get())
        {
            writer.String(*static_cast<std::string*>(value));
            return true;
        }

        if (type == reflect::TypeResolver<string::Symbol>::Get())
        {
            writer.String(static_cast<string::Symbol*>(value)->c_str());
            return true;
        }

        if (IsFixedSize(type->GetBinaryType()))
        {
            writer.Bytes(value, type->size);
            return true;
        }

        return false;
    }

    bool ReadReflected(Reader& reader, reflect::Type* type, void* value)
    {
        if (type->IsEnum())
        {
            const auto* enumType = static_cast<reflect::EnumBase*>(type);
            uint32_t index = 0;
            if (!reader.Value(index) || index >= enumType->GetValueNames().size())
            {
                return false;
            }
            enumType->SetValueFromIndex(index, value);
            return true;
        }

        if (type->IsClass())
        {
            for (const auto& member : static_cast<reflect::Class*>(type)->members)
            {
                if (IsSentField(member) && !ReadReflected(reader, member.type, member.get(value)))
                {
                    return false;
                }
            }
            return true;
        }

        if (type->IsContainer())
        {
            const auto* container = static_cast<reflect::Type_Container*>(type);
            uint32_t count = 0;
            if (container->GetContainerTypeName() != "std::vector<>" || !reader.Value(count) || count > reader.Remaining())
            {
                return false;
            }
            while (container->GetNumContainedElements(value) > count)
            {
                container->RemoveElementByIndex(value, container->GetNumContainedElements(value) - 1);
            }
            while (container->GetNumContainedElements(value) < count)
            {
                container->AddElement(value);
            }
            auto* itemType = container->GetContainedValueType(nullptr);
            for (uint32_t i = 0; i < count; ++i)
            {
                if (!ReadReflected(reader, itemType, container->GetContainedValueByIndex(value, i)))
                {
                    return false;
                }
            }
            return true;
        }

        const bool isString = type == reflect::TypeResolver<std::string>::Get();
        if (isString || type == reflect::TypeResolver<string::Symbol>::Get())
        {
            std::string text;
            if (!reader.String(text))
            {
                return false;
            }
            if (isString)
            {
                *static_cast<std::string*>(value) = std::move(text);
            }
            else
            {
                *static_cast<string::Symbol*>(value) = string::Symbol(text);
            }
            return true;
        }

        if (type->GetBinaryType() == asset::binary::Type::Bool)
        {
            uint8_t byte = 0;
            if (!reader.Value(byte))
            {
                return false;
            }
            *static_cast<bool*>(value) = byte != 0;
            return true;
        }

        return IsFixedSize(type->GetBinaryType()) && reader.Bytes(value, type->size);
    }
}
