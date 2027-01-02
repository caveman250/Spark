#pragma once

#include "PropertyEditor.h"
#include "editor/ui/util/CheckBoxUtil.h"

namespace se::editor::ui::properties
{
    class BoolEditor : public PropertyEditor
    {
        SPARK_CLASS()
    public:
        void SetValue(void* value, const reflect::Type* type) override;
        void* GetValue() const override { return m_Value; }
        void ConstructUI(const PropertyEditorParams& params) override;
        void Update() override;

    private:
        bool* m_Value = nullptr;
        bool m_LastValue = false;
        ui::util::CheckBox m_CheckBox = {};
    };
}
