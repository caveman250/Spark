#pragma once

#include "PropertyEditor.h"

#include "engine/reflect/Reflect.h"

namespace se::editor::ui
{
    struct ShaderVariableProperty;
}

namespace se::editor::ui::properties
{
    class ShaderVariableEditor : public PropertyEditor
    {
        SPARK_CLASS()
    public:
        void SetValue(void* value, const reflect::Type* type) override { m_Value = static_cast<ShaderVariableProperty*>(value); }
        void* GetValue() const override { return m_Value; }
        void ConstructUI(const PropertyEditorParams& params) override;
        void Update() override;

    private:
        ShaderVariableProperty* m_Value = nullptr;
        std::string m_Shown = {};
        ecs::Id m_ComboBoxText = {};
    };
}
