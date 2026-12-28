#pragma once

#include "PropertyEditor.h"

namespace se::editor::ui::properties
{
    class PropertyGroupEditor : public PropertyEditor
    {
    SPARK_CLASS()

    public:
        void SetValue(void*, const reflect::Type*) override {}
        void* GetValue() const override { return nullptr; }
        PropertyTitleMode GetDefaultTitleMode() const override { return PropertyTitleMode::NextLine; }
        void AddEditor(const std::shared_ptr<PropertyEditor>& editor);
        void Update() override;

    private:
        std::vector<std::shared_ptr<PropertyEditor>> m_Editors;
    };
}
