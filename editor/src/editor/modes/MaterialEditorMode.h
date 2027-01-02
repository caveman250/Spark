#pragma once

#include "PreviewEditorMode.h"
#include "editor/ui/PropertiesWindow.h"
#include "editor/ui/ShaderDocumentWindow.h"
#include "editor/ui/ShaderNodeProperties.h"
#include "editor/ui/ShaderVariablesPanel.h"
#include "editor/ui/util/SearchPopupUtil.h"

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

        void Enter() override;
        void Exit() override;
        void Update() override;
        void Save() override;
        bool ShowsGrid() const override { return false; }
        std::string GetOpenShader() const override { return m_OpenShader; }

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

        using ShaderList = std::vector<asset::AssetReference<asset::Shader>>;

        struct ShaderLists
        {
            ShaderList vert = {};
            ShaderList frag = {};

            bool operator==(const ShaderLists&) const = default;
        };

        static ShaderLists GetShaderLists(const render::Material& material);
        bool CanEditShaders() const;
        void SetShaderLists(const ShaderLists& lists);
        void RemoveShader(asset::ShaderType type, size_t index);
        void MoveShader(asset::ShaderType type, size_t from, size_t to);
        void OpenShaderPicker(asset::ShaderType type);
        void UpdateShaderPicker();
        void ApplyShaderLists();
        std::string ValidateShaderLists() const;

        bool IsShaderAsset() const;
        std::shared_ptr<render::Material> GetMaterial() const;
        ui::AssetOutlineItem CreateShaderItem(const std::string& name, asset::ShaderType type, const ShaderList& shaders);
        bool OpenShader(const std::string& shaderPath);
        void CloseShader();
        void ShowEmptyDocument();
        void DestroyEmptyDocument();
        void StoreShaderText();
        void UpdateNodeProperties();
        void CloseNodeProperties();
        std::string SaveShader(const std::string& shaderPath, const ShaderDocument& document);

        static inline std::map<std::string, ShaderDocument> s_Documents = {};

        ShaderLists m_CurrentLists = {};
        ShaderLists m_ValidLists = {};
        ShaderLists m_SavedLists = {};
        std::string m_ShaderListError = {};
        ui::SearchPopupUtil m_ShaderPicker = {};
        std::optional<asset::ShaderType> m_PickerRequest = {};
        asset::ShaderType m_PickerType = {};
        std::string m_MaterialPath = {};
        std::string m_OpenShader = {};
        std::string m_RequestedShader = {};
        std::unique_ptr<ui::ShaderDocumentWindow> m_ShaderWindow = nullptr;
        render::VertexBufferHandle m_PreviewVertexBuffer = {};
        ecs::Id m_EmptyDocument = ecs::InvalidEntity;
        std::map<std::string, std::shared_ptr<ui::ShaderNodePropertyCache>> m_NodePropertyCaches = {};
        std::unique_ptr<ui::PropertiesWindow> m_NodePropertiesWindow = nullptr;
        std::string m_NodePropertiesKey = {};
        std::unique_ptr<ui::ShaderVariablesPanel> m_ShaderVariables = nullptr;
        bool m_WindowIsGraph = false;
        bool m_SaveRequested = false;
        bool m_CloseRequested = false;
    };
}
