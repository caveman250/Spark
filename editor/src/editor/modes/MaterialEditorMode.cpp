#include "MaterialEditorMode.h"

#include "editor/Editor.h"
#include "engine/asset/builder/AssetBuilder.h"
#include "engine/asset/shader/Shader.h"
#include "engine/asset/shader/compiler/ShaderCompiler.h"
#include "engine/asset/util/AssetUtil.h"
#include "engine/io/VFS.h"
#include "engine/render/Material.h"
#include "engine/render/Renderer.h"
#include "engine/ui/util/CodeEditorUtil.h"
#include "engine/render/MaterialInstance.h"
#include "engine/render/preview/PreviewSceneUtil.h"

#include <filesystem>
#include <numbers>

namespace se::editor::modes
{
    static bool HasShaders(const std::vector<asset::AssetReference<asset::Shader>>& shaders)
    {
        return !shaders.empty() && std::ranges::all_of(shaders, [](const auto& shader) { return shader.IsSet(); });
    }

    static std::string FirstErrorLine(const std::string& error)
    {
        const auto marker = error.find("error: ");
        const auto start = marker == std::string::npos ? 0 : marker;
        return error.substr(start, error.find('\n', start) - start);
    }

    std::optional<render::preview::PreviewScene> MaterialEditorMode::CreateScene()
    {
        const auto material = GetMaterial();
        m_MaterialPath = material ? material->m_Path : std::string{};
        if (!material || !HasShaders(material->GetVertShaders()) || !HasShaders(material->GetFragShaders()))
        {
            return std::nullopt;
        }

        const auto preview = m_Asset->GetReflectType() == render::MaterialInstance::GetReflection()
            ? std::make_shared<render::MaterialInstance>(*std::static_pointer_cast<render::MaterialInstance>(m_Asset))
            : std::make_shared<render::MaterialInstance>(asset::AssetReference<render::Material>(m_MaterialPath));
        auto scene = render::preview::CreateMaterialPreviewScene(preview);
        m_PreviewVertexBuffer = scene->meshes.front().vertexBuffer;
        return scene;
    }

    void MaterialEditorMode::UpdateScene(render::preview::PreviewScene& scene)
    {
        PreviewEditorMode::UpdateScene(scene);

        auto& preview = *scene.meshes.front().materialInstance;
        if (m_Asset->GetReflectType() == render::MaterialInstance::GetReflection())
        {
            std::static_pointer_cast<render::MaterialInstance>(m_Asset)->GetUniforms().ApplyTo(preview.GetUniforms());
        }
        else
        {
            GetMaterial()->GetUniformDefaults().ApplyTo(preview.GetUniforms());
        }
        preview.PushUniforms();
    }

    std::optional<ui::AssetOutlineItem> MaterialEditorMode::CreateOutline()
    {
        const auto closeShader = [this]() { m_CloseRequested = true; };
        ui::AssetOutlineItem root = { .name = m_Asset->GetName(), .onSelected = closeShader };
        if (const auto material = GetMaterial())
        {
            root.children.push_back(CreateShaderItem("Vertex Shaders", material->GetVertShaders()));
            root.children.push_back(CreateShaderItem("Fragment Shaders", material->GetFragShaders()));
        }
        return root;
    }

    ui::AssetOutlineItem MaterialEditorMode::CreateShaderItem(const std::string& name, const std::vector<asset::AssetReference<asset::Shader>>& shaders)
    {
        ui::AssetOutlineItem item = { .name = name };
        for (const auto& shader : shaders)
        {
            if (!shader.IsSet())
            {
                item.children.push_back({ .name = "None" });
                continue;
            }
            const std::string path = shader.GetAssetPath();
            item.children.push_back({
                .name = std::filesystem::path(path).stem().string(),
                .onSelected = [this, path]() { m_RequestedShader = path; }
            });
        }
        return item;
    }

    void MaterialEditorMode::Update()
    {
        if (m_CloseRequested)
        {
            m_CloseRequested = false;
            CloseShader();
        }
        if (!m_RequestedShader.empty())
        {
            OpenShader(m_RequestedShader);
            m_RequestedShader.clear();
        }

        PreviewEditorMode::Update();

        if (m_ShaderWindow)
        {
            StoreShaderText();
            const auto& document = s_Documents.at(m_OpenShader);
            const bool modified = document.text != document.savedText;
            std::string status = document.sourcePath;
            if (modified)
            {
                status += "  (modified)";
            }
            else if (!document.error.empty())
            {
                status = "Saved, not compiled: " + document.error;
            }
            m_ShaderWindow->SetStatus(status, !modified && !document.error.empty());
            m_ShaderWindow->Update();
        }

        if (m_SaveRequested)
        {
            m_SaveRequested = false;
            Save();
        }
    }

    void MaterialEditorMode::Exit()
    {
        CloseShader();
        PreviewEditorMode::Exit();
    }

    void MaterialEditorMode::OpenShader(const std::string& shaderPath)
    {
        StoreShaderText();

        const auto shader = asset::AssetReference<asset::Shader>(shaderPath).GetAsset();
        if (!shader)
        {
            return;
        }

        auto& document = s_Documents[shaderPath];
        if (document.text == document.savedText)
        {
            document.sourcePath = shader->m_SourcePath.empty()
                ? asset::util::GetSourcePath(shaderPath, ".ssl")
                : shader->m_SourcePath;
            const auto text = se::ui::util::SanitiseCodeText(io::VFS::Get().ReadText(document.sourcePath).c_str());
            if (text != document.savedText)
            {
                document.error.clear();
            }
            document.savedText = text;
            document.text = text;
        }

        if (!m_ShaderWindow)
        {
            m_ShaderWindow = std::make_unique<ui::ShaderEditorWindow>(m_Editor,
                [this]() { m_SaveRequested = true; },
                [this]() { m_CloseRequested = true; });
            m_ShaderWindow->ConstructUI();
            m_Editor->ShowViewportDocument(m_ShaderWindow->GetWindow());
        }
        m_OpenShader = shaderPath;
        m_ShaderWindow->Open(document.text);
    }

    void MaterialEditorMode::CloseShader()
    {
        if (!m_ShaderWindow)
        {
            return;
        }

        StoreShaderText();
        m_Editor->HideViewportDocument();
        m_ShaderWindow->DestroyUI();
        m_ShaderWindow = nullptr;
        m_OpenShader.clear();
    }

    void MaterialEditorMode::StoreShaderText()
    {
        if (!m_ShaderWindow || m_OpenShader.empty())
        {
            return;
        }

        if (const auto text = m_ShaderWindow->GetText())
        {
            s_Documents[m_OpenShader].text = *text;
        }
    }

    void MaterialEditorMode::Save()
    {
        StoreShaderText();

        if (const auto material = GetMaterial())
        {
            for (const auto* shaders : { &material->GetVertShaders(), &material->GetFragShaders() })
            {
                for (const auto& shader : *shaders)
                {
                    const auto document = s_Documents.find(shader.GetAssetPath());
                    if (document == s_Documents.end() || document->second.text == document->second.savedText)
                    {
                        continue;
                    }

                    io::VFS::Get().WriteText(document->second.sourcePath, document->second.text);
                    document->second.savedText = document->second.text;
                    document->second.error = SaveShader(document->first, document->second);
                    if (!document->second.error.empty())
                    {
                        debug::Log::Error("Shader {} was saved but did not compile: {}", document->second.sourcePath, document->second.error);
                    }
                }
            }
        }

        PreviewEditorMode::Save();
    }

    std::string MaterialEditorMode::SaveShader(const std::string& shaderPath, const ShaderDocument& document)
    {
        std::string error = {};
        const auto compiled = asset::shader::ShaderCompiler::CompileShaderSource(document.text, error);
        if (!compiled)
        {
            return error;
        }

        const auto shader = asset::AssetReference<asset::Shader>(shaderPath).GetAsset();
        const auto candidate = std::make_shared<asset::Shader>(*compiled);
        if (candidate->GetType() != shader->GetType())
        {
            return "A shader cannot change between SSL_VERTEX and SSL_FRAGMENT";
        }
        if (!candidate->IsMainDeclared())
        {
            return "The shader has no main function";
        }

        auto desc = GetMaterial()->CreateDesc();
        std::ranges::replace(desc.vertShaders, shader, candidate);
        std::ranges::replace(desc.fragShaders, shader, candidate);

        auto* renderer = render::Renderer::Get<render::Renderer>();
        error = renderer->ValidateMaterial(desc, m_PreviewVertexBuffer);
        if (!error.empty())
        {
            return FirstErrorLine(error);
        }

        renderer->WaitForIdle();
        *shader = *candidate;
        shader->IncrementRevision();
        asset::builder::AssetBuilder::ProcessAsset(document.sourcePath, shaderPath);
        return {};
    }

    bool MaterialEditorMode::NeedsRebuild() const
    {
        const auto material = GetMaterial();
        return m_MaterialPath != (material ? material->m_Path : std::string{});
    }

    math::Vec3 MaterialEditorMode::GetCameraRot() const
    {
        return { 0.f, std::numbers::pi_v<float>, 0.f };
    }

    std::shared_ptr<render::Material> MaterialEditorMode::GetMaterial() const
    {
        if (m_Asset->GetReflectType() == render::MaterialInstance::GetReflection())
        {
            return std::static_pointer_cast<render::MaterialInstance>(m_Asset)->GetMaterial();
        }
        return std::static_pointer_cast<render::Material>(m_Asset);
    }
}
