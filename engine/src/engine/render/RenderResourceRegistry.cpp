#include "RenderResourceRegistry.h"

#include "Renderer.h"

namespace se::render
{
    const RenderResourceRegistry::Slot* RenderResourceRegistry::FindSlot(const ResourceHandle& handle) const
    {
        if (!handle)
        {
            return nullptr;
        }

        const Slot& slot = m_Slots[handle.m_Index];
        return SPARK_VERIFY(slot.generation == handle.m_Generation) ? &slot : nullptr;
    }

    void RenderResourceRegistry::Insert(ResourceHandle& handle, std::shared_ptr<void> resource)
    {
        std::unique_lock lock(m_SlotsMutex);
        uint32_t index;
        if (m_FreeSlots.empty())
        {
            index = static_cast<uint32_t>(m_Slots.size());
            m_Slots.emplace_back();
        }
        else
        {
            index = m_FreeSlots.back();
            m_FreeSlots.pop_back();
        }

        Slot& slot = m_Slots[index];
        slot.resource = std::move(resource);
        slot.refCount = 1;
        handle.m_Index = index;
        handle.m_Generation = slot.generation;
    }

    void RenderResourceRegistry::AddRef(const ResourceHandle& handle)
    {
        auto* renderer = Renderer::Get<Renderer>();
        if (!handle || !renderer)
        {
            return;
        }

        auto& registry = renderer->m_Resources;
        std::shared_lock lock(registry.m_SlotsMutex);
        ++registry.m_Slots[handle.m_Index].refCount;
    }

    void RenderResourceRegistry::Release(const ResourceHandle& handle)
    {
        auto* renderer = Renderer::Get<Renderer>();
        if (!handle || !renderer)
        {
            return;
        }

        auto& registry = renderer->m_Resources;
        std::shared_lock lock(registry.m_SlotsMutex);
        if (--registry.m_Slots[handle.m_Index].refCount == 0)
        {
            std::lock_guard garbageLock(registry.m_GarbageMutex);
            registry.m_UnreferencedSlots.push_back(handle.m_Index);
        }
    }

    void RenderResourceRegistry::CollectGarbage()
    {
        while (true)
        {
            std::vector<uint32_t> unreferenced;
            {
                std::lock_guard garbageLock(m_GarbageMutex);
                unreferenced.swap(m_UnreferencedSlots);
            }

            if (unreferenced.empty())
            {
                return;
            }

            std::vector<std::shared_ptr<void>> garbage;
            garbage.reserve(unreferenced.size());
            {
                std::unique_lock lock(m_SlotsMutex);
                for (const uint32_t index : unreferenced)
                {
                    Slot& slot = m_Slots[index];
                    garbage.push_back(std::move(slot.resource));
                    ++slot.generation;
                    m_FreeSlots.push_back(index);
                }
            }

            // garbage is destroyed here
        }
    }
}
