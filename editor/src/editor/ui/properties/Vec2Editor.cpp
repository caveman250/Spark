#include "Vec2Editor.h"
#include "util/VectorEditorUtil.h"

#include <engine/Application.h>
#include <engine/ui/components/RectTransformComponent.h>

namespace se::editor::ui::properties
{
    DEFINE_PROPERTY_EDITOR(math::Vec2, Vec2Editor, Vec2);

    void Vec2Editor::SetValue(void* value, const reflect::Type*)
    {
        m_Value = static_cast<math::Vec2*>(value);
    }

    void Vec2Editor::ConstructUI(const PropertyEditorParams& params)
    {
        PropertyEditor::ConstructUI(params);

        auto app = Application::Get();
        auto world = app->GetWorld();
        auto editor = app->GetEditor();

        auto box = world->CreateEntity(editor->GetEditorScene(), "Vect2 Editor Box");
        auto* boxRect = world->AddComponent<se::ui::components::RectTransformComponent>(box);
        world->AddComponent<WidgetComponent>(box);
        boxRect->anchors = { params.constructTitle ? params.valueAnchor : 0.f, 1.f, 0.f, 1.f };
        world->AddChild(m_Content, box);

        util::AddAxis(m_XEditor, "X", &m_Value->x, box, { 0.f, 0.5f, 0.f, 1.f }, { 0.78f, 0.31f, 0.31f, 1.f });
        m_XEditor.GetRectTransform()->maxX = -2;
        util::AddAxis(m_YEditor, "Y", &m_Value->y, box, { 0.5f, 1.f, 0.f, 1.f }, { 0.37f, 0.67f, 0.33f, 1.f });
        m_YEditor.GetRectTransform()->minX = -2;
    }

    void Vec2Editor::Update()
    {
        m_XEditor.SetValue(&m_Value->x, nullptr);
        m_XEditor.Update();
        m_YEditor.SetValue(&m_Value->y, nullptr);
        m_YEditor.Update();
    }
}
