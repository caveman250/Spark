#pragma once

#include "engine/ui/components/CodeEditorComponent.h"

namespace se::ui::util
{
    struct CodeEditorMetrics
    {
        int pixelSize = 0;
        float scale = 1.f;
        float advance = 0.f;
        float lineHeight = 0.f;
        float gutterWidth = 0.f;
    };

    std::optional<CodeEditorMetrics> GetCodeEditorMetrics(const components::CodeEditorComponent& editor);

    void ClampCodeScroll(components::CodeEditorComponent& editor, const CodeEditorMetrics& metrics, const Rect& rect);
}
