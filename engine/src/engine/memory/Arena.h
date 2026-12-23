#pragma once
#include "spark.h"

#include <vector>

namespace se::memory
{
    struct ObjectRecord
    {
        void* objects_begin;
        uint32_t objects_count;
        ObjectRecord* next;
        virtual void Release(void* obj) = 0;
    };


    template <typename T>
    struct ObjectRecordTemplated : ObjectRecord
    {
        void Release(void* obj) override
        {
            for (uint32_t i = 0; i < objects_count; ++i)
            {
                (static_cast<T*>(obj) + i)->~T();
            }
        }
    };

    struct ObjectRecordReflected : ObjectRecord
    {
        reflect::Type* type = nullptr;

        void Release(void* obj) override
        {
            for (uint32_t i = 0; i < objects_count; ++i)
            {
                type->destructor(static_cast<uint8_t*>(obj) + i * type->size);
            }
        }
    };

    // Allocations stay where they are until Reset. When a block fills up, another one is added.
    class Arena
    {
    public:
        Arena(size_t capacity = 65535);
        Arena(const Arena&) = delete;
        Arena& operator=(const Arena&) = delete;
        ~Arena();
        template <typename T, typename... Args>
        T* Alloc(Args &&... args);
        void* Alloc(reflect::Type* type);
        // useful for allocating via a base class. Does not call new
        template<typename BaseClass>
        void* AllocUninitialized(size_t size);
        template <typename T>
        T* Alloc(size_t n);
        void Reset();
        void ResetAndReleaseMemory();

    private:
        void ReleaseObjects() const;
        char* Allocate(size_t size);
        void FreeFullBlocks();

        char* m_Arena;
        std::vector<char*> m_FullBlocks = {};
        size_t m_BlockSize = 0; // in chars
        ObjectRecord* m_ObjectRecordsBegin = nullptr;
        size_t m_Current = 0; // in chars
        size_t m_Capacity = 0; // in chars
    };

    template <typename T, typename ... Args>
    T* Arena::Alloc(Args &&... args)
    {
        char* item = Allocate(sizeof(T));
        char* recordMemory = item ? Allocate(sizeof(ObjectRecordTemplated<T>)) : nullptr;
        if (!recordMemory)
        {
            return nullptr;
        }

        ObjectRecordTemplated<T>* record = new (recordMemory) ObjectRecordTemplated<T>();
        record->next = m_ObjectRecordsBegin;
        record->objects_begin = item;
        record->objects_count = 1;
        m_ObjectRecordsBegin = record;

        return new (item) T(std::forward<Args>(args)...);
    }

    template<typename BaseClass>
    void* Arena::AllocUninitialized(size_t size)
    {
        char* item = Allocate(size);
        char* recordMemory = item ? Allocate(sizeof(ObjectRecordTemplated<BaseClass>)) : nullptr;
        if (!recordMemory)
        {
            return nullptr;
        }

        ObjectRecordTemplated<BaseClass>* record = new (recordMemory) ObjectRecordTemplated<BaseClass>();
        record->next = m_ObjectRecordsBegin;
        record->objects_begin = item;
        record->objects_count = 1;
        m_ObjectRecordsBegin = record;

        return item;
    }

    template <typename T>
    T* Arena:: Alloc(size_t n)
    {
        char* item = Allocate(n * sizeof(T));
        char* recordMemory = item ? Allocate(sizeof(ObjectRecordTemplated<T>)) : nullptr;
        if (!recordMemory)
        {
            return nullptr;
        }

        ObjectRecordTemplated<T>* record = new (recordMemory) ObjectRecordTemplated<T>();
        record->next = m_ObjectRecordsBegin;
        record->objects_begin = item;
        record->objects_count = static_cast<uint32_t>(n);
        m_ObjectRecordsBegin = record;

        return reinterpret_cast<T*>(item);
    }
}
