#pragma once
#include "System.h"
#include "engine/Application.h"

namespace se::ecs
{
    typedef uint64_t RuntimeSignalHandle;

    struct SignalHandle
    {
        SPARK_POD_CLASS()

        SPARK_MEMBER(Serialized)
        std::string systemName = {};

        SPARK_MEMBER(Serialized)
        std::string functionName = {};

        auto operator==(const SignalHandle& rhs) const
        {
            return systemName == rhs.systemName &&
                functionName == rhs.functionName;
        }
    };

    class BaseSignal : public reflect::ObjectBase
    {
    };

    template <typename... Cs>
    class Signal : public BaseSignal
    {
        SPARK_CLASS_TEMPLATED()
    public:
        // Runtime only
        RuntimeSignalHandle Subscribe(std::function<void(Cs...)>&& func);
        void Unsubscribe(RuntimeSignalHandle handle);

        // Serialised (System methods only!)
        const SignalHandle& Subscribe(const std::string& systemName, const std::string& functionName);
        void Unsubscribe(const SignalHandle& handle);

        void Broadcast(Cs... cs);

    private:
        RuntimeSignalHandle m_HandleCounter;
        std::vector<std::pair<RuntimeSignalHandle, std::function<void(Cs...)>>> m_RegisteredRuntimeHandles;

        SPARK_MEMBER(Serialized)
        std::vector<SignalHandle> m_RegisteredHandles = {};
    };

    template <typename T>
    void CollectComponentId(std::vector<Id>& vec)
    {
        vec.push_back(T::GetComponentId());
    }

    template <typename... Cs>
    void Signal<Cs...>::Unsubscribe(RuntimeSignalHandle handle)
    {
        auto it = std::ranges::find_if(m_RegisteredRuntimeHandles, [handle](const auto& pair){ return pair.first == handle; });
        if (it != m_RegisteredRuntimeHandles.end())
        {
            m_RegisteredRuntimeHandles.erase(it);
        }
    }

    template <typename... Cs>
    void Signal<Cs...>::Broadcast(Cs... cs)
    {
        // The call holds copies, as this signal may move or be destroyed before the frame ends.
        Application::Get()->GetWorld()->AddPendingSignal(
            [runtimeHandles = m_RegisteredRuntimeHandles, handles = m_RegisteredHandles, args = std::make_tuple(cs...)]
            {
                for (const auto& [id, func] : runtimeHandles)
                {
                    std::apply(func, args);
                }

                if (handles.empty())
                {
                    return;
                }

                auto* world = Application::Get()->GetWorld();
                const auto argList = std::apply([](const auto&... values) { return std::vector<std::any>{ values... }; }, args);
                for (const auto& signal : handles)
                {
                    const auto reflect = static_cast<reflect::System*>(reflect::TypeFromString(signal.systemName));
                    world->GetAppSystem(reflect->GetStaticId())->Invoke(signal.functionName, argList);
                }
            });
    }

    template <typename... Cs>
    RuntimeSignalHandle Signal<Cs...>::Subscribe(std::function<void(Cs...)> &&func)
    {
        RuntimeSignalHandle id = m_HandleCounter++;

        m_RegisteredRuntimeHandles.push_back(std::make_pair(id, std::move(func)));
        return id;
    }

    template<typename ... Cs>
    const SignalHandle& Signal<Cs...>::Subscribe(const std::string& systemName,
        const std::string& functionName)
    {
        return m_RegisteredHandles.emplace_back(SignalHandle
            {
                .systemName = systemName,
                .functionName = functionName
            });
    }

    template<typename ... Cs>
    void Signal<Cs...>::Unsubscribe(const SignalHandle& handle)
    {
        auto [first, last] = std::ranges::remove(m_RegisteredHandles, handle);
        m_RegisteredHandles.erase(first, last);
    }
}

#include "se_ecs_Signal.generated.h"