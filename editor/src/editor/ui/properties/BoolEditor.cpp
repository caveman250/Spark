#include "BoolEditor.h"

#include "editor/ui/properties/util/PropertyUtil.h"
#include "engine/Application.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/WidgetComponent.h"

namespace se::editor::ui::properties
{
    DEFINE_PROPERTY_EDITOR(bool, BoolEditor, bool);

    void BoolEditor::SetValue(void* value, const reflect::Type*)
    {
        m_Value = static_cast<bool*>(value);
    }

    void BoolEditor::ConstructUI(const PropertyEditorParams& params)
    {
        PropertyEditor::ConstructUI(params);

        auto app = Application::Get();
        auto world = app->GetWorld();
        auto editor = app->GetEditor();

        auto bg = world->CreateEntity(editor->GetEditorScene(), "Bool Editor");
        auto bgTransform = world->AddComponent<RectTransformComponent>(bg);
        const float left = params.constructTitle ? params.valueAnchor : 0.f;
        bgTransform->anchors = { .left = left, .right = left, .top = 0.f, .bottom = 0.f };
        bgTransform->maxX = 18;
        bgTransform->minY = 2;
        bgTransform->maxY = 20;

        world->AddComponent<WidgetComponent>(bg);
        world->AddChild(m_Content, bg);

        m_RectTransform->maxY = PropertyRowHeight;
        m_CheckBox = ui::util::CreateCheckBox(bg, *m_Value, [this]()
        {
            util::PushValue<bool>(m_Target, *m_Value, !*m_Value);
        });
        m_LastValue = *m_Value;
    }

    void BoolEditor::Update()
    {
        if (m_Value && m_LastValue != *m_Value)
        {
            m_LastValue = *m_Value;
            ui::util::SetCheckBoxChecked(m_CheckBox, m_LastValue);
        }
    }
}
