#include "VectorEditorUtil.h"

#include "engine/Application.h"

namespace se::editor::ui::properties::util
{
    void AddAxis(NumberEditor<float>& axis,
                 const std::string& name,
                 float* value,
                 const ecs::Id& parent,
                 const se::ui::Anchors& anchors,
                 const math::Vec4& colour)
    {
        axis.SetValue(value, nullptr);
        axis.ConstructUI({
            .name = name,
            .type = reflect::TypeResolver<float>::Get(),
            .value = value,
            .anchors = anchors,
            .accent = colour
        });
        Application::Get()->GetWorld()->AddChild(parent, axis.GetWidgetId());
    }
}
