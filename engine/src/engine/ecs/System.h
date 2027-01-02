#pragma once

#include "World.h"
#include "engine/Application.h"
#include "SystemUtil.h"

namespace se
{
    class Application;
}

namespace se::ecs
{
    class System : public reflect::ObjectBase
    {
    public:
        virtual ~System() {}

        virtual void OnInit(const QueryResults&) {}
        virtual void OnUpdate(const QueryResults&) {}
        virtual void OnFixedUpdate(const QueryResults&) {}
        virtual void OnLateUpdate(const QueryResults&) {}
        virtual void OnRender(const QueryResults&) {}
        virtual void OnSimulate(const QueryResults&) {}
        virtual void OnShutdown(const QueryResults&) {}

        template<typename Func>
        void RunQuery(Func&& func)
        {
            Application::Get()->GetWorld()->RunQuery(m_Declaration.componentUsage, m_Declaration.variantComponentUsage, m_Declaration.singletonComponentUsage, func);
        }

        template<typename Func>
        void RunChildQuery(const Id& entity, const HeirachyQueryDeclaration& declaration, Func&& func)
        {
            Application::Get()->GetWorld()->ChildEach(entity, this, declaration, func);
        }

        template<typename Func>
        void RunHeirachyQuery(const Id& child, const HeirachyQueryDeclaration& declaration, Func&& func)
        {
            Application::Get()->GetWorld()->HierarchyQuery(child, this, declaration, func);
        }

        template<typename Func>
        void RunQueryOnParent(const Id& entity, const HeirachyQueryDeclaration& declaration, Func&& func)
        {
            Application::Get()->GetWorld()->ParentQuery(entity, this, declaration, func);
        }

        template<typename Func>
        void RunRecursiveChildQuery(const Id& entity, const HeirachyQueryDeclaration& declaration, Func&& func)
        {
            Application::Get()->GetWorld()->RecursiveChildEach(entity, this, declaration, func);
        }

        bool DependsOn(const Id& other) const;
        const SystemDeclaration& GetDeclaration() const { return m_Declaration; }
        virtual bool ImplementsUpdateMethod() const { return false; }
        virtual bool ImplementsRenderMethod() const { return false; }
        virtual bool ImplementsSimulateMethod() const { return false; }
        virtual bool ImplementsFixedUpdateMethod() const { return false; }
        virtual bool ImplementsLateUpdateMethod() const { return false; }

    private:
        void Init();
        void Update();
        void FixedUpdate();
        void LateUpdate();
        void Render();
        void Simulate(SystemPass pass);
        void Shutdown();

        SystemDeclaration m_Declaration;

        friend class World;
    };

    class EngineSystem : public System
    {
    };

    class AppSystem : public System
    {
    };
}
