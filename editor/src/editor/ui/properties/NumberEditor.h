#pragma once

#include "engine/Application.h"
#include "PropertyEditor.h"
#include "util/PropertyUtil.h"
#include "engine/math/math.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/ui/components/EditableTextComponent.h"
#include "inttypes.h"
#include "editor/Transactions.h"
#include "engine/asset/AssetManager.h"
#include "engine/asset/shader/Shader.h"
#include "engine/io/VFS.h"
#include "engine/render/Material.h"
#include "engine/ui/util/EditableTextUtil.h"

namespace se::editor::ui::properties
{
    template <typename T>
    concept Number = std::is_integral_v<T> || std::is_floating_point_v<T>;

    template <Number N>
    class NumberEditor : public PropertyEditor
    {
        SPARK_CLASS_TEMPLATED()

    public:
        void SetValue(void* value, const reflect::Type* type) override;
        void* GetValue() const override { return m_Value; }
        void ConstructUI(const PropertyEditorParams& params) override;
        void Update() override;

    private:
        N* m_Value = nullptr;
        ecs::Id m_Label;
        util::PropertyField m_Field = {};
        bool m_FieldActive = false;
        N m_DragStartValue = {};
    };

    SPARK_INSTANTIATE_TEMPLATE(NumberEditor, char);
    SPARK_INSTANTIATE_TEMPLATE(NumberEditor, int8_t);
    SPARK_INSTANTIATE_TEMPLATE(NumberEditor, uint8_t);
    SPARK_INSTANTIATE_TEMPLATE(NumberEditor, int16_t);
    SPARK_INSTANTIATE_TEMPLATE(NumberEditor, uint16_t);
    SPARK_INSTANTIATE_TEMPLATE(NumberEditor, int32_t);
    SPARK_INSTANTIATE_TEMPLATE(NumberEditor, uint32_t);
    SPARK_INSTANTIATE_TEMPLATE(NumberEditor, int64_t);
    SPARK_INSTANTIATE_TEMPLATE(NumberEditor, uint64_t);
    SPARK_INSTANTIATE_TEMPLATE(NumberEditor, float);
    SPARK_INSTANTIATE_TEMPLATE(NumberEditor, double);

    template <typename T>
    T CreateScanfVal()
    {
        return T();
    }

    template <Number N>
    void NumberEditor<N>::SetValue(void* value, const reflect::Type*)
    {
        m_Value = static_cast<N*>(value);
    }

    template <Number N>
    void NumberEditor<N>::ConstructUI(const PropertyEditorParams& params)
    {
        PropertyEditor::ConstructUI(params);

        constexpr int fontSize = 14;

        auto* app = Application::Get();
        auto* world = app->GetWorld();
        auto* editor = app->GetEditor();

        m_Field = util::CreateField("Int Editor", m_Content, params);

        auto editText = se::ui::util::CreateEditableText(world, "/engine_assets/fonts/CascadiaCode.sass", fontSize, editor->GetEditorScene());
        m_Label = editText.entity;

        editText.text->text = std::format("{}", *m_Value);
        std::function cb = [this](std::string newVal)
        {
            N oldVal = *m_Value;
            auto i = CreateScanfVal<N>();
            bool valid = false;

            if constexpr (std::is_same_v<N, char>)
            {
                if (SSCANF(newVal.data(), "%c", &i, 1) == 1)
                {
                    valid = true;
                }
            }
            else if constexpr (std::is_same_v<N, int8_t>)
            {
                if (SSCANF(newVal.data(), "%" PRIi8, &i) == 1)
                {
                    valid = true;
                }
            }
            else if constexpr (std::is_same_v<N, uint8_t>)
            {
                if (SSCANF(newVal.data(), "%" PRIu8, &i) == 1)
                {
                    valid = true;
                }
            }
            else if constexpr (std::is_same_v<N, int16_t>)
            {
                if (SSCANF(newVal.data(), "%" PRIi16, &i) == 1)
                {
                    valid = true;
                }
            }
            else if constexpr (std::is_same_v<N, uint16_t>)
            {
                if (SSCANF(newVal.data(), "%" PRIu16, &i) == 1)
                {
                    valid = true;
                }
            }
            else if constexpr (std::is_same_v<N, int32_t>)
            {
                if (SSCANF(newVal.data(), "%" PRIi32, &i) == 1)
                {
                    valid = true;
                }
            }
            else if constexpr (std::is_same_v<N, uint32_t>)
            {
                if (SSCANF(newVal.data(), "%" PRIu32, &i) == 1)
                {
                    valid = true;
                }
            }
            else if constexpr (std::is_same_v<N, int64_t>)
            {
                if (SSCANF(newVal.data(), "%" PRIi64, &i) == 1)
                {
                    valid = true;
                }
            }
            else if constexpr (std::is_same_v<N, uint64_t>)
            {
                if (SSCANF(newVal.data(), "%" PRIu64, &i) == 1)
                {
                    valid = true;
                }
            }
            else if constexpr (std::is_same_v<N, float>)
            {
                if (SSCANF(newVal.data(), "%f", &i) == 1)
                {
                    valid = true;
                }
            }
            else if constexpr (std::is_same_v<N, double>)
            {
                if (SSCANF(newVal.data(), "%lf", &i) == 1)
                {
                    valid = true;
                }
            }
            else
            {
                SPARK_ASSERT(false);
            }

            if (valid)
            {
                Transactions::Get()->PushAction([value = m_Value, i]()
                {
                    *value = i;
                },
                [value = m_Value, oldVal]()
                {
                    *value = oldVal;
                });
            }
        };
        editText.text->onComitted.Subscribe(std::move(cb));

        editText.text->dragToEdit = true;
        editText.text->onDragStarted.Subscribe([this]()
        {
            m_DragStartValue = *m_Value;
        });
        editText.text->onDragged.Subscribe([this](const float distance)
        {
            const double start = static_cast<double>(m_DragStartValue);
            const double minSpeed = std::is_floating_point_v<N> ? 0.01 : 0.1;
            const double change = distance * std::max(minSpeed, std::abs(start) * 0.005);

            if constexpr (std::is_floating_point_v<N>)
            {
                *m_Value = static_cast<N>(start + change);
            }
            else
            {
                constexpr N lowest = (std::numeric_limits<N>::lowest)();
                constexpr N highest = (std::numeric_limits<N>::max)();
                const double step = std::round(change);

                if (step >= static_cast<double>(highest) - start)
                {
                    *m_Value = highest;
                }
                else if (step <= static_cast<double>(lowest) - start)
                {
                    *m_Value = lowest;
                }
                else
                {
                    const auto offset = static_cast<int64_t>(std::clamp(step, -9e18, 9e18));
                    *m_Value = static_cast<N>(static_cast<uint64_t>(m_DragStartValue) + static_cast<uint64_t>(offset));
                }
            }
        });
        editText.text->onDragEnded.Subscribe([this]()
        {
            const N newVal = *m_Value;
            const N oldVal = m_DragStartValue;
            if (newVal == oldVal)
            {
                return;
            }

            Transactions::Get()->PushAction([value = m_Value, newVal]()
            {
                *value = newVal;
            },
            [value = m_Value, oldVal]()
            {
                *value = oldVal;
            });
        });

        auto labelRect = world->AddComponent<RectTransformComponent>(m_Label);
        labelRect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        labelRect->minX = params.accent ? 5.f : 4.f;
        labelRect->maxX = 2;
        labelRect->minY = PropertyTextOffset - 1.f;
        world->AddChild(m_Field.inner, m_Label);
    }

    template <Number N>
    void NumberEditor<N>::Update()
    {
        if (auto text = Application::Get()->GetWorld()->GetComponent<EditableTextComponent>(m_Label))
        {
            if (text->inEditMode != m_FieldActive)
            {
                m_FieldActive = text->inEditMode;
                util::SetFieldActive(m_Field, m_FieldActive);
            }

            if constexpr (std::is_floating_point_v<N>)
            {
                text->text = std::format("{:.2f}", *m_Value);
            }
            else
            {
                text->text = std::format("{}", *m_Value);
            }
        }
    }
}

#include "se_editor_ui_properties_NumberEditor.generated.h"
