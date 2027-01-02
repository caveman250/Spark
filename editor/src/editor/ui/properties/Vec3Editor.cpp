#include "Vec3Editor.h"

#include <engine/Application.h>
#include <engine/ui/components/RectTransformComponent.h>

namespace se::editor::ui::properties
{
    DEFINE_PROPERTY_EDITOR(math::Vec3, Vec3Editor, Vec3);

    static void AddAxis(NumberEditor<float>& axis,
                        const std::string& name,
                        float* value,
                        const ecs::Id& parent,
                        const se::ui::Anchors& anchors,
                        const math::Vec4& colour)
    {
        axis.SetValue(value, nullptr);
        axis.ConstructUI({
            .name = name,
            .type = reflect::TypeResolver<float>::Get(),
            .value = value,
            .anchors = anchors,
            .accent = colour
        });
        Application::Get()->GetWorld()->AddChild(parent, axis.GetWidgetId());
    }

    void Vec3Editor::SetValue(void* value, const reflect::Type*)
    {
        m_Value = static_cast<math::Vec3*>(value);
    }

    void Vec3Editor::ConstructUI(const PropertyEditorParams& params)
    {
        PropertyEditor::ConstructUI(params);

        auto app = Application::Get();
        auto world = app->GetWorld();
        auto editor = app->GetEditor();

        auto box = world->CreateEntity(editor->GetEditorScene(), "Vect3 Editor Box");
        auto* boxRect = world->AddComponent<se::ui::components::RectTransformComponent>(box);
        world->AddComponent<WidgetComponent>(box);
        boxRect->anchors = { params.constructTitle ? params.valueAnchor : 0.f, 1.f, 0.f, 1.f };
        world->AddChild(m_Content, box);

        AddAxis(m_XEditor, "X", &m_Value->x, box, { 0.f, 0.3333f, 0.f, 1.f }, { 0.78f, 0.31f, 0.31f, 1.f });
        m_XEditor.GetRectTransform()->maxX = -2;
        AddAxis(m_YEditor, "Y", &m_Value->y, box, { 0.3333f, 0.6667f, 0.f, 1.f }, { 0.37f, 0.67f, 0.33f, 1.f });
        m_YEditor.GetRectTransform()->minX = 1;
        m_YEditor.GetRectTransform()->maxX = 1;
        AddAxis(m_ZEditor, "Z", &m_Value->z, box, { 0.6667f, 1.f, 0.f, 1.f }, { 0.31f, 0.51f, 0.84f, 1.f });
        m_ZEditor.GetRectTransform()->minX = -2;
    }

    void Vec3Editor::Update()
    {
        m_ZEditor.SetValue(&m_Value->x, nullptr);
        m_XEditor.Update();
        m_YEditor.SetValue(&m_Value->y, nullptr);
        m_YEditor.Update();
        m_ZEditor.SetValue(&m_Value->z, nullptr);
        m_ZEditor.Update();
    }
}
