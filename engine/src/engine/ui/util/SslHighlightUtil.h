#pragma once

#include "engine/ui/components/CodeEditorComponent.h"
#include "engine/ui/components/SslHighlightComponent.h"

namespace se::ui::util
{
    void ApplySslHighlight(components::CodeEditorComponent& editor, const components::SslHighlightComponent& highlight);
}
