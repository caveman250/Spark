#pragma once

#include "engine/Application.h"
#include "PropertyEditor.h"
#include "util/PropertyUtil.h"
#include "engine/math/math.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/ui/components/EditableTextComponent.h"
#include "engine/asset/AssetManager.h"
#include "engine/asset/shader/Shader.h"
#include "engine/render/Material.h"
#include "engine/ui/util/EditableTextUtil.h"
#include "editor/Transactions.h"

namespace se::editor::ui::properties
{
    template <typename S>
    class StringEditor : public PropertyEditor
    {
        SPARK_CLASS_TEMPLATED()

    public:
        void SetValue(void* value, const reflect::Type* type) override;
        void* GetValue() const override { return m_Value; }
        void ConstructUI(const PropertyEditorParams& params) override;
        void Update() override;

    private:
        S* m_Value = nullptr;
        ecs::Id m_Label;
        util::PropertyField m_Field = {};
        bool m_FieldActive = false;
    };

    SPARK_INSTANTIATE_TEMPLATE(StringEditor, std::string);

    template <typename S>
    void StringEditor<S>::SetValue(void* value, const reflect::Type*)
    {
        m_Value = static_cast<S*>(value);
    }

    template <typename S>
    void StringEditor<S>::ConstructUI(const PropertyEditorParams& params)
    {
        PropertyEditor::ConstructUI(params);

        constexpr int fontSize = 14;

        auto* app = Application::Get();
        auto* world = app->GetWorld();
        auto* editor = app->GetEditor();

        m_Field = util::CreateField("String Editor", m_Content, params);

        auto editText = se::ui::util::CreateEditableText(world, "/engine_assets/fonts/CascadiaCode.sass", fontSize, editor->GetEditorScene());
        m_Label = editText.entity;
        editText.text->text = std::format("{}", *m_Value);
        std::function cb = [this](std::string newVal)
        {
            S oldVal = *m_Value;
            Transactions::Get()->PushAction([value = m_Value, newVal]()
            {
                *value = newVal.data();
            },
            [value = m_Value, oldVal]()
            {
                *value = oldVal;
            });
        };
        editText.text->onComitted.Subscribe(std::move(cb));
        editText.text->wrap = se::ui::text::WrapMode::Crop;

        auto labelRect = world->AddComponent<RectTransformComponent>(m_Label);
        labelRect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        labelRect->minX = params.accent ? 5.f : 4.f;
        labelRect->maxX = 2;
        labelRect->minY = PropertyTextOffset - 1.f;
        world->AddChild(m_Field.inner, m_Label);
    }

    template <typename S>
    void StringEditor<S>::Update()
    {
        if (auto text = Application::Get()->GetWorld()->GetComponent<EditableTextComponent>(m_Label))
        {
            if (text->inEditMode != m_FieldActive)
            {
                m_FieldActive = text->inEditMode;
                util::SetFieldActive(m_Field, m_FieldActive);
            }

            text->text = std::format("{}", *m_Value);
        }
    }
}

#include "se_editor_ui_properties_StringEditor.generated.h"
