#pragma once

#include "spark.h"
#include "editor/ui/properties/PropertyEditor.h"
#include "engine/reflect/Reflect.h"

namespace se::editor::ui::properties::util
{
    ecs::Id CreateMissingPropertyEditorText(reflect::Type* type, float leftAnchor, int minY);

    struct PropertyField
    {
        ecs::Id root = {};
        ecs::Id inner = {};
    };

    PropertyField CreateField(const std::string& name, const ecs::Id& parent, const PropertyEditorParams& params);
    void SetFieldActive(const PropertyField& field, bool active);

    std::string GetDisplayName(std::string_view name);
    std::string GetDisplayName(const reflect::Class::Member& member);
    std::string GetComponentDisplayName(std::string_view typeName);
}
