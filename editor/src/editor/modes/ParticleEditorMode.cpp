#include "ParticleEditorMode.h"

#include "editor/Editor.h"
#include "editor/Transactions.h"
#include "engine/Application.h"
#include "engine/ecs/components/TransformComponent.h"
#include "engine/particles/components/ParticleSystemComponent.h"
#include "engine/particles/util/ParticleUtil.h"

namespace se::editor::modes
{
    static constexpr float PreviewRestartDelay = 0.5f;

    ParticleEditorMode::ParticleEditorMode(Editor* editor, const std::shared_ptr<asset::Asset>& asset)
        : AssetEditorMode(editor, asset)
    {
    }

    ParticleEditorMode::~ParticleEditorMode() = default;

    void ParticleEditorMode::Enter()
    {
        const auto system = std::static_pointer_cast<particles::ParticleSystem>(m_Asset);
        for (const auto& emitter : system->m_Emitters)
        {
            m_Emitters.push_back(StoreEmitter(emitter));
        }

        m_Preview = std::make_shared<particles::ParticleSystem>();
        m_Preview->m_Path = m_Asset->m_Path;
        m_Preview->m_Emitters = CopyEmitters();

        AssetEditorMode::Enter();

        m_EmittersWindow = std::make_unique<ui::EmittersWindow>(m_Editor, this);
        m_EmittersWindow->ConstructUI();
        m_Editor->ShowLeftPanel(m_EmittersWindow->GetWindow());

        if (!m_Emitters.empty())
        {
            SelectEmitter(m_Emitters.front());
        }
    }

    void ParticleEditorMode::Exit()
    {
        m_Editor->ShowOutline();
        m_EmittersWindow->DestroyUI();
        m_EmittersWindow = nullptr;
        AssetEditorMode::Exit();
    }

    void ParticleEditorMode::Update()
    {
        m_Preview->m_Emitters = CopyEmitters();

        auto* world = Application::Get()->GetWorld();
        if (auto* component = world->GetComponent<particles::components::ParticleSystemComponent>(m_Root))
        {
            component->paused = m_Paused;
            if (component->finished && !m_Paused)
            {
                m_RestartTimer += Application::Get()->GetDeltaTime();
                if (m_RestartTimer >= PreviewRestartDelay)
                {
                    particles::util::Restart(*component);
                    m_RestartTimer = 0.f;
                }
            }
        }

        m_EmittersWindow->Update();
    }

    void ParticleEditorMode::Save()
    {
        std::static_pointer_cast<particles::ParticleSystem>(m_Asset)->m_Emitters = CopyEmitters();
        Editor::SaveAsset(m_Asset);
    }

    void ParticleEditorMode::OnPlayPressed()
    {
        m_Paused = false;
        m_RestartTimer = 0.f;
        auto* world = Application::Get()->GetWorld();
        if (auto* component = world->GetComponent<particles::components::ParticleSystemComponent>(m_Root))
        {
            particles::util::Restart(*component);
        }
    }

    void ParticleEditorMode::OnPausePressed()
    {
        m_Paused = !m_Paused;
    }

    bool ParticleEditorMode::Copy()
    {
        if (const auto* selected = GetSelectedEmitter())
        {
            m_Clipboard = *selected;
        }
        return true;
    }

    bool ParticleEditorMode::Cut()
    {
        Copy();
        Delete();
        return true;
    }

    bool ParticleEditorMode::Paste()
    {
        if (m_Clipboard)
        {
            InsertEmitter(*m_Clipboard, m_Emitters.size());
        }
        return true;
    }

    bool ParticleEditorMode::Delete()
    {
        auto* selected = GetSelectedEmitter();
        if (!selected)
        {
            return false;
        }

        RemoveEmitter(selected);
        return true;
    }

    particles::ParticleEmitter* ParticleEditorMode::GetSelectedEmitter() const
    {
        const auto* selected = m_Editor->GetSelectedSingletonComponent();
        const auto it = std::ranges::find_if(m_Emitters, [selected](const auto* emitter) { return emitter == selected; });
        return it != m_Emitters.end() ? *it : nullptr;
    }

    void ParticleEditorMode::SelectEmitter(particles::ParticleEmitter* emitter)
    {
        m_Editor->SelectSingletonComponent(emitter, true);
    }

    void ParticleEditorMode::AddEmitter()
    {
        InsertEmitter(particles::ParticleEmitter(), m_Emitters.size());
    }

    void ParticleEditorMode::DuplicateEmitter(particles::ParticleEmitter* emitter)
    {
        const auto it = std::ranges::find(m_Emitters, emitter);
        if (it != m_Emitters.end())
        {
            InsertEmitter(*emitter, it - m_Emitters.begin() + 1);
        }
    }

    void ParticleEditorMode::RemoveEmitter(particles::ParticleEmitter* emitter)
    {
        auto emitters = m_Emitters;
        std::erase(emitters, emitter);
        SetEmitters(emitters);
    }

    void ParticleEditorMode::MoveEmitter(particles::ParticleEmitter* emitter, const int offset)
    {
        const auto it = std::ranges::find(m_Emitters, emitter);
        if (it == m_Emitters.end())
        {
            return;
        }

        const auto index = it - m_Emitters.begin();
        const auto target = index + offset;
        if (target < 0 || target >= static_cast<std::ptrdiff_t>(m_Emitters.size()))
        {
            return;
        }

        auto emitters = m_Emitters;
        std::swap(emitters[index], emitters[target]);
        SetEmitters(emitters);
    }

    void ParticleEditorMode::ToggleEmitter(particles::ParticleEmitter* emitter)
    {
        const bool enabled = emitter->enabled;
        Transactions::Get()->PushAction([emitter, enabled]()
        {
            emitter->enabled = !enabled;
        },
        [emitter, enabled]()
        {
            emitter->enabled = enabled;
        });
    }

    ecs::Id ParticleEditorMode::CreateRootEntity()
    {
        auto* world = Application::Get()->GetWorld();
        const ecs::Id entity = world->CreateEntity(m_Editor->GetModeManager().GetAssetScene(), "Particle Preview");
        world->AddComponent<ecs::components::TransformComponent>(entity)->pos = { 0.f, 0.5f, 0.f };
        world->AddComponent<particles::components::ParticleSystemComponent>(entity)->system = m_Preview;
        return entity;
    }

    particles::ParticleEmitter* ParticleEditorMode::StoreEmitter(const particles::ParticleEmitter& emitter)
    {
        return m_EmitterStorage.emplace_back(std::make_unique<particles::ParticleEmitter>(emitter)).get();
    }

    void ParticleEditorMode::InsertEmitter(const particles::ParticleEmitter& emitter, const size_t index)
    {
        auto* stored = StoreEmitter(emitter);
        auto emitters = m_Emitters;
        emitters.insert(emitters.begin() + index, stored);
        SetEmitters(emitters);
        SelectEmitter(stored);
    }

    void ParticleEditorMode::SetEmitters(const std::vector<particles::ParticleEmitter*>& emitters)
    {
        const auto apply = [this](const std::vector<particles::ParticleEmitter*>& value)
        {
            const bool hadSelection = GetSelectedEmitter() != nullptr;
            m_Emitters = value;
            if (hadSelection && !GetSelectedEmitter())
            {
                m_Editor->SelectSingletonComponent(nullptr, true);
            }

            auto* world = Application::Get()->GetWorld();
            if (auto* component = world->GetComponent<particles::components::ParticleSystemComponent>(m_Root))
            {
                particles::util::Restart(*component);
            }
        };

        Transactions::Get()->PushAction([apply, emitters]() { apply(emitters); },
            [apply, before = m_Emitters]() { apply(before); });
    }

    std::vector<particles::ParticleEmitter> ParticleEditorMode::CopyEmitters() const
    {
        std::vector<particles::ParticleEmitter> emitters;
        emitters.reserve(m_Emitters.size());
        for (const auto* emitter : m_Emitters)
        {
            emitters.push_back(*emitter);
        }
        return emitters;
    }
}
