#pragma once

#include "ResourceHandle.h"

#include <atomic>
#include <deque>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <vector>

namespace se::render
{
    class RenderResourceRegistry
    {
    public:
        template <typename THandle>
        THandle Add(std::shared_ptr<void> resource);

        template <typename T>
        std::shared_ptr<T> Get(const ResourceHandle& handle) const;

        void CollectGarbage();

        static void AddRef(const ResourceHandle& handle);
        static void Release(const ResourceHandle& handle);

    private:
        struct Slot
        {
            std::shared_ptr<void> resource = nullptr;
            std::atomic<uint32_t> refCount = 0;
            uint32_t generation = 1;
        };

        const Slot* FindSlot(const ResourceHandle& handle) const;
        void Insert(ResourceHandle& handle, std::shared_ptr<void> resource);

        mutable std::shared_mutex m_SlotsMutex = {};
        std::deque<Slot> m_Slots = {};
        std::vector<uint32_t> m_FreeSlots = {};

        std::mutex m_GarbageMutex = {};
        std::vector<uint32_t> m_UnreferencedSlots = {};
    };

    template <typename THandle>
    THandle RenderResourceRegistry::Add(std::shared_ptr<void> resource)
    {
        THandle handle;
        if (resource)
        {
            Insert(handle, std::move(resource));
        }
        return handle;
    }

    template <typename T>
    std::shared_ptr<T> RenderResourceRegistry::Get(const ResourceHandle& handle) const
    {
        std::shared_lock lock(m_SlotsMutex);
        const Slot* slot = FindSlot(handle);
        return slot ? std::static_pointer_cast<T>(slot->resource) : nullptr;
    }
}
