#pragma once

#include "NumberEditor.h"
#include "PropertyEditor.h"
#include "engine/ui/Anchors.h"

namespace se::editor::ui::properties
{
    class AnchorsEditor : public PropertyEditor
    {
        SPARK_CLASS()
    public:
        void SetValue(void* value, const reflect::Type* type) override;
        void* GetValue() const override { return m_Value; }
        void ConstructUI(const PropertyEditorParams& params) override;
        void Update() override;

    private:
        se::ui::Anchors* m_Value = nullptr;
        NumberEditor<float> m_LeftEditor;
        NumberEditor<float> m_RightEditor;
        NumberEditor<float> m_TopEditor;
        NumberEditor<float> m_BottomEditor;
    };
}
