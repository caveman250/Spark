#pragma once

#include "PreviewEditorMode.h"

namespace se::editor::modes
{
    class TextureEditorMode : public PreviewEditorMode
    {
    public:
        using PreviewEditorMode::PreviewEditorMode;

        bool ShowsGrid() const override { return false; }

    protected:
        std::optional<render::preview::PreviewScene> CreateScene() override;
        void UpdateScene(render::preview::PreviewScene& scene) override;
    };
}
