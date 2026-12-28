#pragma once

#include "PreviewEditorMode.h"
#include "editor/ui/ShaderDocumentWindow.h"

namespace se::render
{
    class Material;
    class MaterialInstance;
}

namespace se::editor::modes
{
    class MaterialEditorMode : public PreviewEditorMode
    {
    public:
        using PreviewEditorMode::PreviewEditorMode;

        void Enter() override;
        void Exit() override;
        void Update() override;
        void Save() override;
        bool ShowsGrid() const override { return false; }

    protected:
        std::optional<render::preview::PreviewScene> CreateScene() override;
        void UpdateScene(render::preview::PreviewScene& scene) override;
        std::optional<ui::AssetOutlineItem> CreateOutline() override;
        bool NeedsRebuild() const override;
        math::Vec3 GetCameraPos() const override { return { 0.f, 0.f, 3.5f }; }
        math::Vec3 GetCameraRot() const override;

    private:
        struct ShaderDocument
        {
            std::string sourcePath = {};
            std::string savedText = {};
            std::string text = {};
            std::string error = {};
            bool isGraph = false;
        };

        bool IsShaderAsset() const;
        std::shared_ptr<render::Material> GetMaterial() const;
        ui::AssetOutlineItem CreateShaderItem(const std::string& name, const std::vector<asset::AssetReference<asset::Shader>>& shaders);
        bool OpenShader(const std::string& shaderPath);
        void CloseShader();
        void StoreShaderText();
        std::string SaveShader(const std::string& shaderPath, const ShaderDocument& document);

        static inline std::map<std::string, ShaderDocument> s_Documents = {};

        std::shared_ptr<render::MaterialInstance> m_ShaderPreview = nullptr;
        std::string m_MaterialPath = {};
        std::string m_OpenShader = {};
        std::string m_RequestedShader = {};
        std::unique_ptr<ui::ShaderDocumentWindow> m_ShaderWindow = nullptr;
        render::VertexBufferHandle m_PreviewVertexBuffer = {};
        bool m_WindowIsGraph = false;
        bool m_SaveRequested = false;
        bool m_CloseRequested = false;
        bool m_PreviewDirty = false;
    };
}
