#pragma once

#include "editor/ui/properties/NumberEditor.h"

namespace se::editor::ui::properties::util
{
    void AddAxis(NumberEditor<float>& axis,
                 const std::string& name,
                 const PropertyEditorParams& params,
                 size_t index,
                 const ecs::Id& parent,
                 const se::ui::Anchors& anchors,
                 const math::Vec4& colour);
}
