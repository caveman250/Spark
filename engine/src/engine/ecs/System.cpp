#include "System.h"

#include "engine/net/util/SimulationUtil.h"

namespace se::ecs
{
    bool System::DependsOn(const Id& other) const
    {
        return std::ranges::contains(m_Declaration.dependencies, other);
    }

    void System::Init()
    {
        RunQuery(std::bind(&System::OnInit, this, std::placeholders::_1));
    }

    void System::Update()
    {
        Application::Get()->GetWorld()->RunQuery(m_Declaration.componentUsage, m_Declaration.variantComponentUsage, m_Declaration.singletonComponentUsage,
                                                 std::bind(&System::OnUpdate, this, std::placeholders::_1),
                                                 { .deltaTime = Application::Get()->GetDeltaTime() });
    }

    void System::FixedUpdate()
    {
        Application::Get()->GetWorld()->RunQuery(m_Declaration.componentUsage, m_Declaration.variantComponentUsage, m_Declaration.singletonComponentUsage,
                                                 std::bind(&System::OnFixedUpdate, this, std::placeholders::_1),
                                                 { .deltaTime = Application::Get()->GetDeltaTime() });
    }

    void System::LateUpdate()
    {
        Application::Get()->GetWorld()->RunQuery(m_Declaration.componentUsage, m_Declaration.variantComponentUsage, m_Declaration.singletonComponentUsage,
                                                 std::bind(&System::OnLateUpdate, this, std::placeholders::_1),
                                                 { .deltaTime = Application::Get()->GetDeltaTime() });
    }

    void System::Simulate(SystemPass pass)
    {
        pass.system = net::util::SimulationUtil::HashSystemName(GetReflectType()->name);
        Application::Get()->GetWorld()->RunQuery(m_Declaration.componentUsage, m_Declaration.variantComponentUsage, m_Declaration.singletonComponentUsage,
                                                 std::bind(&System::OnSimulate, this, std::placeholders::_1), pass);
    }

    void System::Render()
    {
        RunQuery(std::bind(&System::OnRender, this, std::placeholders::_1));
    }

    void System::Shutdown()
    {
        RunQuery(std::bind(&System::OnShutdown, this, std::placeholders::_1));
    }
}
