#pragma once

#include "PropertyEditor.h"
#include "editor/ui/util/CheckBoxUtil.h"
#include "engine/math/math.h"

namespace se::editor::ui::properties
{
    class CollisionMatrixEditor : public PropertyEditor
    {
        SPARK_CLASS()
    public:
        void SetValue(void* value, const reflect::Type* type) override;
        void* GetValue() const override { return m_Value; }
        void ConstructUI(const PropertyEditorParams& params) override;
        void Update() override;

    private:
        ui::util::CheckBox CreateCheckBox(const math::Vec2& pos, const math::Vec2& size, const string::Symbol& a, const string::Symbol& b);

        void* m_Value = nullptr;
        std::vector<std::tuple<ui::util::CheckBox, string::Symbol, string::Symbol, bool>> m_CheckBoxes = {};
    };
}
