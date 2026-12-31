#include "Transactions.h"

namespace se::editor
{
    Transactions* Transactions::Get()
    {
        static Transactions* s_Instance = nullptr;
        if (!s_Instance)
        {
            s_Instance = new Transactions();
        }

        return s_Instance;
    }

    void Transactions::PushEntityAction(TransactionEntities entities, EntityAction apply, EntityAction undo)
    {
        auto lock = std::lock_guard(m_Mutex);
        InvalidateFrom(m_TransactionIndex);
        const auto owned = std::make_shared<TransactionEntities>(std::move(entities));
        m_Transactions.emplace_back(Transaction
            {
                .apply = [apply = std::move(apply), owned] { apply(*owned); },
                .undo = [undo = std::move(undo), owned] { undo(*owned); },
                .entities = owned
            });
        m_Transactions.back().apply();
        m_TransactionIndex++;
    }

    // Does not lock, as it is called from within actions.
    void Transactions::Remap(const TransactionEntities& from, const TransactionEntities& to)
    {
        std::unordered_map<ecs::Id, ecs::Id> replacements;
        for (size_t i = 0; i < from.size() && i < to.size(); ++i)
        {
            replacements.emplace(from[i], to[i]);
        }

        for (const auto& transaction : m_Transactions)
        {
            if (!transaction.entities)
            {
                continue;
            }
            for (auto& entity : *transaction.entities)
            {
                if (const auto it = replacements.find(entity); it != replacements.end())
                {
                    entity = it->second;
                }
            }
        }
    }

    void Transactions::Undo()
    {
        if (m_TransactionIndex > 0)
        {
            const auto& transaction = m_Transactions[m_TransactionIndex - 1];
            transaction.undo();
            m_TransactionIndex--;
        }
    }

    void Transactions::Redo()
    {
        if (m_TransactionIndex < m_Transactions.size())
        {
            const auto& transaction = m_Transactions[m_TransactionIndex];
            transaction.apply();
            m_TransactionIndex++;
        }
    }

    void Transactions::DiscardFrom(const size_t position)
    {
        auto lock = std::lock_guard(m_Mutex);
        m_TransactionIndex = std::min(position, m_TransactionIndex);
        InvalidateFrom(m_TransactionIndex);
    }

    void Transactions::InvalidateFrom(const size_t i)
    {
        if (i < m_Transactions.size())
        {
            m_Transactions.erase(m_Transactions.begin() + i, m_Transactions.end());
        }
    }
}
