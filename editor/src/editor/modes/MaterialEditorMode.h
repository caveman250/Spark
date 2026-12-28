#pragma once

#include "PreviewEditorMode.h"

namespace se::render
{
    class Material;
}

namespace se::editor::modes
{
    class MaterialEditorMode : public PreviewEditorMode
    {
    public:
        using PreviewEditorMode::PreviewEditorMode;

        bool ShowsGrid() const override { return false; }

    protected:
        std::optional<render::preview::PreviewScene> CreateScene() override;
        void UpdateScene(render::preview::PreviewScene& scene) override;
        std::optional<ui::AssetOutlineItem> CreateOutline() const override;
        bool NeedsRebuild() const override;
        math::Vec3 GetCameraPos() const override { return { 0.f, 0.f, 3.5f }; }
        math::Vec3 GetCameraRot() const override;

    private:
        std::shared_ptr<render::Material> GetMaterial() const;

        std::string m_MaterialPath = {};
    };
}
