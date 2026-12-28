#pragma once

#include "EditorMode.h"

namespace se::editor::modes
{
    class SceneEditorMode : public EditorMode
    {
    public:
        using EditorMode::EditorMode;
        void Save() override;
    };
}
