#pragma once

#include "AssetEditorMode.h"
#include "editor/ui/AssetOutlineWindow.h"
#include "editor/ui/ShaderOutlineWindow.h"
#include "engine/render/preview/PreviewScene.h"

namespace se::editor::modes
{
    class PreviewEditorMode : public AssetEditorMode
    {
    public:
        PreviewEditorMode(Editor* editor, const std::shared_ptr<asset::Asset>& asset);
        ~PreviewEditorMode() override;

        void Enter() override;
        void Exit() override;
        void Update() override;
        void Save() override;
        void Render(size_t renderGroup) override;

        math::Vec4 GetClearColour() const override { return { 0.16f, 0.16f, 0.16f, 1.f }; }
        bool WantsExit() const override;
        bool IsPreviewedAsset(const std::shared_ptr<asset::Asset>& asset) const override;

        void OnPlayPressed() override {}
        void OnPausePressed() override {}
        bool IsPaused() const override { return false; }
        bool Delete() override;

    protected:
        virtual std::optional<render::preview::PreviewScene> CreateScene() = 0;
        virtual void UpdateScene(render::preview::PreviewScene& scene);
        virtual std::optional<ui::AssetOutlineItem> CreateOutline() { return std::nullopt; }
        virtual bool NeedsRebuild() const { return false; }
        ecs::Id CreateRootEntity() override { return ecs::InvalidEntity; }
        void RequestExit() { m_ExitRequested = true; }
        void RequestRebuild() { m_RebuildRequested = true; }
        void RefreshOutline();
        void ShowShaderOutline(std::unique_ptr<ui::ShaderOutlineWindow> outline);
        void HideShaderOutline();

    private:
        void Rebuild();

        std::optional<render::preview::PreviewScene> m_Scene = {};
        std::unique_ptr<ui::AssetOutlineWindow> m_OutlineWindow = nullptr;
        std::unique_ptr<ui::ShaderOutlineWindow> m_ShaderOutline = nullptr;
        bool m_RebuildRequested = true;
        bool m_ExitRequested = false;
    };
}
