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

    PropertyResolver ResolveChild(const PropertyResolver& parent, std::function<void*(void*)> getChild);
    void PushEdit(const PropertyTarget& target, std::function<void(void*)> apply, std::function<void(void*)> undo);

    template <typename T>
    void PushValue(const PropertyTarget& target, const T& oldValue, const T& newValue)
    {
        PushEdit(target,
        [newValue](void* value) { *static_cast<T*>(value) = newValue; },
        [oldValue](void* value) { *static_cast<T*>(value) = oldValue; });
    }

    std::string GetDisplayName(std::string_view name);
    std::string GetDisplayName(const reflect::Class::Member& member);
    std::string GetComponentDisplayName(std::string_view typeName);
}
