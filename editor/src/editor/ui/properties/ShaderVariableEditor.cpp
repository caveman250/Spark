#include "ShaderVariableEditor.h"

#include "editor/Editor.h"
#include "editor/ui/ShaderNodeProperties.h"
#include "editor/ui/Style.h"
#include "editor/ui/properties/util/PropertyUtil.h"
#include "engine/Application.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/TextComponent.h"
#include "engine/ui/util/ComboBoxUtil.h"

namespace se::editor::ui::properties
{
    DEFINE_PROPERTY_EDITOR(se::editor::ui::ShaderVariableProperty, ShaderVariableEditor, ShaderVariableProperty);

    void ShaderVariableEditor::ConstructUI(const PropertyEditorParams& params)
    {
        PropertyEditor::ConstructUI(params);

        auto app = Application::Get();
        auto world = app->GetWorld();

        const auto& options = m_Value->options;
        const auto selected = std::ranges::find(options, m_Value->name);
        se::ui::util::ComboBoxParams comboBoxParams =
        {
            .fontSize = style::FontSize,
            .options = options,
            .onItemSelected = [this, options](int item)
            {
                util::PushEdit(m_Target,
                [next = options[item]](void* value) { static_cast<ShaderVariableProperty*>(value)->name = next; },
                [previous = m_Value->name](void* value) { static_cast<ShaderVariableProperty*>(value)->name = previous; });
            },
            .selectedIndex = selected == options.end() ? 0 : static_cast<int>(selected - options.begin()),
            .scene = app->GetEditor()->GetEditorScene(),
            .minHeight = PropertyRowHeight
        };

        auto comboBox = se::ui::util::CreateComboBox(comboBoxParams);
        m_ComboBoxText = comboBox.collapsedText;
        m_Shown = m_Value->name;
        comboBox.rectTransform->anchors = { .left = params.constructTitle ? params.valueAnchor : 0.f, .right = 1.f, .top = 0.f, .bottom = 0.f };
        world->AddChild(m_Content, comboBox.id);
    }

    void ShaderVariableEditor::Update()
    {
        if (m_Value->name == m_Shown)
        {
            return;
        }
        if (auto* text = Application::Get()->GetWorld()->GetComponent<se::ui::components::TextComponent>(m_ComboBoxText))
        {
            text->text = m_Value->name;
            m_Shown = m_Value->name;
        }
    }
}
