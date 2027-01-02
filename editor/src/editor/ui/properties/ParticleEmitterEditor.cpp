#include "ParticleEmitterEditor.h"

#include "PropertyGroupEditor.h"
#include "engine/Application.h"
#include "engine/particles/ParticleEmitter.h"
#include "util/PropertyUtil.h"

namespace se::editor::ui::properties
{
    DEFINE_PROPERTY_EDITOR(particles::ParticleEmitter, ParticleEmitterEditor, ParticleEmitter);

    struct MemberGroup
    {
        std::string name = {};
        std::vector<std::string> members = {};
    };

    static const std::vector<MemberGroup>& GetEmitterGroups()
    {
        static const std::vector<MemberGroup> groups = {
            { "General", { "name", "enabled", "looping", "startDelay", "duration" } },
            { "Emission", { "spawnRate", "burstCount", "maxParticles", "lifetimeMin", "lifetimeMax" } },
            { "Shape", { "offset", "spawnRadius", "direction", "spreadAngle" } },
            { "Motion", { "speedMin", "speedMax", "gravity", "drag", "maxSpin" } },
            { "Size", { "startSize", "endSize", "sizeVariance" } },
            { "Colour", { "startColour", "endColour", "startAlpha", "endAlpha" } },
            { "Rendering", { "blend", "texture" } }
        };
        return groups;
    }

    void ParticleEmitterEditor::ConstructUI(const PropertyEditorParams& params)
    {
        PropertyEditor::ConstructUI(params);

        auto* world = Application::Get()->GetWorld();

        std::vector<MemberGroup> groups = GetEmitterGroups();
        MemberGroup other = { "Other", {} };
        for (const auto& member : m_Type->members)
        {
            const bool grouped = std::ranges::any_of(groups, [&member](const MemberGroup& group)
            {
                return std::ranges::find(group.members, std::string(member.name)) != group.members.end();
            });

            if (member.serialized && !grouped)
            {
                other.members.emplace_back(member.name);
            }
        }

        if (!other.members.empty())
        {
            groups.push_back(other);
        }

        for (const auto& group : groups)
        {
            auto groupEditor = std::make_shared<PropertyGroupEditor>();
            groupEditor->ConstructUI({
                .name = group.name,
                .anchors = { 0.f, 1.f, 0.f, 0.f },
                .collapsed = false,
                .withBackground = true,
                .constructTitle = true
            });
            world->AddChild(m_Content, groupEditor->GetWidgetId());
            m_Editors.push_back(groupEditor);

            for (const auto& memberName : group.members)
            {
                const auto member = std::ranges::find_if(m_Type->members, [&memberName](const auto& candidate)
                {
                    return std::string(candidate.name) == memberName;
                });

                if (member == m_Type->members.end() || !member->serialized)
                {
                    continue;
                }

                PropertyEditorParams memberParams = {
                    .name = util::GetDisplayName(*member),
                    .type = member->type,
                    .value = m_Value ? member->get(m_Value) : nullptr,
                    .anchors = { 0.f, 1.f, 0.f, 0.f },
                    .collapsed = true,
                    .withBackground = false,
                    .constructTitle = true,
                    .entity = params.entity,
                    .resolve = util::ResolveChild(params.resolve, member->get)
                };

                if (const auto editor = CreatePropertyEditor(memberParams))
                {
                    groupEditor->AddEditor(editor);
                }
                else
                {
                    world->AddChild(groupEditor->GetContentId(), util::CreateMissingPropertyEditorText(member->type, 0.f, 0));
                }
            }
        }
    }
}
