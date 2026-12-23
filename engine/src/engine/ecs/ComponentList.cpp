#include "ComponentList.h"
#include "engine/ui/components/TextComponent.h"

#include <cstdlib>
#include <limits>
#include <memory>
#include <new>
#include <utility>

namespace se::ecs
{
    ComponentList::ComponentList(reflect::Type* type)
        : m_ElementType(type)
    {
    }

    ComponentList::~ComponentList()
    {
        DestroyComponents();
        std::free(m_Data);
    }

    ComponentList::ComponentList(ComponentList&& other) noexcept
        : m_ElementType(std::exchange(other.m_ElementType, nullptr)),
          m_Count(std::exchange(other.m_Count, 0)),
          m_Capacity(std::exchange(other.m_Capacity, 0)),
          m_Data(std::exchange(other.m_Data, nullptr))
    {
    }

    ComponentList& ComponentList::operator=(ComponentList&& other) noexcept
    {
        if (this != &other)
        {
            DestroyComponents();
            std::free(m_Data);
            m_ElementType = std::exchange(other.m_ElementType, nullptr);
            m_Count = std::exchange(other.m_Count, 0);
            m_Capacity = std::exchange(other.m_Capacity, 0);
            m_Data = std::exchange(other.m_Data, nullptr);
        }
        return *this;
    }

    uint8_t* ComponentList::GetComponent(size_t index) const
    {
        return m_Data + index * m_ElementType->GetTypeSize();
    }

    void ComponentList::AddComponent(uint8_t* data)
    {
        if (!EnsureCapacity(m_Count + 1))
        {
            return;
        }
        uint8_t* comp = GetComponent(m_Count);
        m_ElementType->inplace_move_constructor(comp, data);
        m_Count++;
    }

    uint8_t* ComponentList::ReserveComponent()
    {
        if (!EnsureCapacity(m_Count + 1))
        {
            return nullptr;
        }
        return GetComponent(m_Count);
    }

    void ComponentList::CommitComponent()
    {
        if (!SPARK_VERIFY(m_Count < m_Capacity))
        {
            return;
        }
        ++m_Count;
    }

    void ComponentList::RemoveComponent(size_t index)
    {
        if (SPARK_VERIFY(index < m_Count))
        {
            m_ElementType->destructor(GetComponent(index));
            const size_t lastIndex = m_Count - 1;
            for (; index < lastIndex; ++index)
            {
                const size_t oldIndex = index + 1;
                uint8_t* oldData = GetComponent(oldIndex);

                uint8_t* dest = GetComponent(index);
                m_ElementType->inplace_move_constructor(dest, oldData);
                m_ElementType->destructor(oldData);
            }
            m_Count--;
        }
    }

    void ComponentList::RemoveComponents(const std::vector<bool>& remove)
    {
        if (!SPARK_VERIFY(remove.size() == m_Count))
        {
            return;
        }

        size_t next = 0;
        for (size_t index = 0; index < m_Count; ++index)
        {
            if (!remove[index])
            {
                if (next != index)
                {
                    m_ElementType->inplace_move_constructor(GetComponent(next), GetComponent(index));
                    m_ElementType->destructor(GetComponent(index));
                }
                ++next;
            }
            else
            {
                m_ElementType->destructor(GetComponent(index));
            }
        }
        m_Count = next;
    }

    bool ComponentList::EnsureCapacity(const size_t requiredCapacity)
    {
        if (requiredCapacity <= m_Capacity)
        {
            return true;
        }

        const size_t elementSize = m_ElementType->GetTypeSize();
        if (!SPARK_VERIFY(elementSize > 0 && requiredCapacity <= std::numeric_limits<size_t>::max() / elementSize))
        {
            return false;
        }

        size_t newCapacity = m_Capacity == 0 ? 16 : m_Capacity;
        while (newCapacity < requiredCapacity)
        {
            if (newCapacity > std::numeric_limits<size_t>::max() / 2)
            {
                newCapacity = requiredCapacity;
                break;
            }
            newCapacity *= 2;
        }

        auto* newData = static_cast<uint8_t*>(std::malloc(newCapacity * elementSize));
        if (!SPARK_VERIFY(newData))
        {
            return false;
        }

        for (size_t index = 0; index < m_Count; ++index)
        {
            auto* oldComponent = GetComponent(index);
            auto* newComponent = newData + index * elementSize;
            m_ElementType->inplace_move_constructor(newComponent, oldComponent);
            m_ElementType->destructor(oldComponent);
        }

        std::free(m_Data);
        m_Data = newData;
        m_Capacity = newCapacity;
        return true;
    }

    void ComponentList::DestroyComponents()
    {
        if (m_ElementType)
        {
            for (size_t index = 0; index < m_Count; ++index)
            {
                m_ElementType->destructor(GetComponent(index));
            }
        }
        m_Count = 0;
    }
}