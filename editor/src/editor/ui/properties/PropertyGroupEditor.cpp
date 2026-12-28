#include "PropertyGroupEditor.h"

#include "engine/Application.h"

namespace se::editor::ui::properties
{
    void PropertyGroupEditor::AddEditor(const std::shared_ptr<PropertyEditor>& editor)
    {
        Application::Get()->GetWorld()->AddChild(m_Content, editor->GetWidgetId());
        m_Editors.push_back(editor);
    }

    void PropertyGroupEditor::Update()
    {
        for (const auto& editor : m_Editors)
        {
            editor->Update();
        }
    }
}
