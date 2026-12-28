#pragma once

#include "PreviewEditorMode.h"

namespace se::editor::modes
{
    class MeshEditorMode : public PreviewEditorMode
    {
    public:
        using PreviewEditorMode::PreviewEditorMode;

    protected:
        std::optional<render::preview::PreviewScene> CreateScene() override;
        std::optional<ui::AssetOutlineItem> CreateOutline() const override;
        math::Vec3 GetCameraPos() const override;
        math::Vec3 GetCameraRot() const override;

    private:
        const asset::StaticMesh& GetMesh() const;
    };
}
