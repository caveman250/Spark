#include "Arena.h"

namespace se::memory
{
    Arena::Arena(size_t capacity)
    {
        m_BlockSize = capacity;
        m_Capacity = capacity;
        m_Arena = static_cast<char*>(malloc(m_Capacity));
    }

    Arena::~Arena()
    {
        ResetAndReleaseMemory();
    }

    void* Arena::Alloc(reflect::Type* type)
    {
        char* item = Allocate(type->size);
        char* recordMemory = item ? Allocate(sizeof(ObjectRecordReflected)) : nullptr;
        if (!recordMemory)
        {
            return nullptr;
        }

        ObjectRecordReflected* record = new (recordMemory)ObjectRecordReflected();
        record->type = type;
        record->next = m_ObjectRecordsBegin;
        record->objects_begin = item;
        record->objects_count = 1;
        m_ObjectRecordsBegin = record;

        return type->inplace_constructor(item);
    }

    char* Arena::Allocate(const size_t size)
    {
        if (!m_Arena || m_Current + size > m_Capacity)
        {
            const size_t capacity = std::max(m_BlockSize, size);
            auto* block = static_cast<char*>(malloc(capacity));
            if (!SPARK_VERIFY(block))
            {
                return nullptr;
            }

            if (m_Arena)
            {
                m_FullBlocks.push_back(m_Arena);
            }
            m_Arena = block;
            m_Capacity = capacity;
            m_Current = 0;
        }

        char* item = m_Arena + m_Current;
        m_Current += size;
        return item;
    }

    void Arena::FreeFullBlocks()
    {
        for (char* block : m_FullBlocks)
        {
            free(block);
        }
        m_FullBlocks.clear();
    }

    void Arena::Reset()
    {
        ReleaseObjects();
        FreeFullBlocks();
        m_Current = 0;
        m_ObjectRecordsBegin = nullptr;
    }

    void Arena::ResetAndReleaseMemory()
    {
        ReleaseObjects();
        FreeFullBlocks();
        free(m_Arena);
        m_Arena = nullptr;
        m_Capacity = 0;
        m_Current = 0;
        m_ObjectRecordsBegin = nullptr;
    }

    void Arena::ReleaseObjects() const
    {
        if (m_ObjectRecordsBegin)
        {
            for (ObjectRecord* objRecord = m_ObjectRecordsBegin; objRecord != nullptr; objRecord = objRecord->next)
            {
                objRecord->Release(objRecord->objects_begin);
            }
        }
    }
}