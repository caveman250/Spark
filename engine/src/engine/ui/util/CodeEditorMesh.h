#pragma once

#include "CodeEditorLayout.h"
#include "engine/render/MaterialInstance.h"

namespace se::ui::util
{
    void BuildCodeEditorMeshes(components::CodeEditorComponent& editor, const CodeEditorMetrics& metrics, const Rect& rect);
    std::shared_ptr<render::MaterialInstance> CreateCodeEditorMaterial(const components::CodeEditorComponent& editor, bool isText, int pixelSize);
}
