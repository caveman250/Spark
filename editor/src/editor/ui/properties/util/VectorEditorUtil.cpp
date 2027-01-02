#include "VectorEditorUtil.h"

#include "engine/Application.h"

namespace se::editor::ui::properties::util
{
    void AddAxis(NumberEditor<float>& axis,
                 const std::string& name,
                 const PropertyEditorParams& params,
                 const size_t index,
                 const ecs::Id& parent,
                 const se::ui::Anchors& anchors,
                 const math::Vec4& colour)
    {
        float* value = static_cast<float*>(params.value) + index;
        axis.SetValue(value, nullptr);
        axis.ConstructUI({
            .name = name,
            .type = reflect::TypeResolver<float>::Get(),
            .value = value,
            .anchors = anchors,
            .entity = params.entity,
            .accent = colour,
            .resolve = ResolveChild(params.resolve, [index](void* vector) { return static_cast<float*>(vector) + index; })
        });
        Application::Get()->GetWorld()->AddChild(parent, axis.GetWidgetId());
    }
}
