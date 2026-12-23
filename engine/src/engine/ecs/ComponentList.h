#pragma once

#include "engine/reflect/Reflect_fwd.h"

#include <vector>

namespace se::ecs
{
    class ComponentList
    {
    public:
        explicit ComponentList(reflect::Type* type);
        ~ComponentList();

        ComponentList(const ComponentList&) = delete;
        ComponentList& operator=(const ComponentList&) = delete;
        ComponentList(ComponentList&& other) noexcept;
        ComponentList& operator=(ComponentList&& other) noexcept;

        uint8_t* GetComponent(size_t index) const;
        void AddComponent(uint8_t* data);
        uint8_t* ReserveComponent();
        void CommitComponent();
        void RemoveComponent(size_t index);
        void RemoveComponents(const std::vector<bool>& remove);

        uint8_t* Data() const { return m_Data; }
        size_t Count() const { return m_Count; }

    private:
        bool EnsureCapacity(size_t requiredCapacity);
        void DestroyComponents();

        reflect::Type* m_ElementType = nullptr;
        size_t m_Count = 0;
        size_t m_Capacity = 0;
        uint8_t* m_Data = nullptr;

        friend class World;
    };
}