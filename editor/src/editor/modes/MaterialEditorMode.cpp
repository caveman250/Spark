#include "MaterialEditorMode.h"

#include "editor/Editor.h"
#include "editor/ui/GraphShaderEditorWindow.h"
#include "editor/ui/ShaderEditorWindow.h"
#include "engine/asset/shader/GraphShader.h"
#include "engine/asset/shader/graph/ShaderGraphCompiler.h"
#include "engine/asset/shader/graph/ShaderGraphNodes.h"
#include "engine/asset/builder/AssetBuilder.h"
#include "engine/asset/shader/Shader.h"
#include "engine/asset/shader/compiler/ShaderCompiler.h"
#include "engine/asset/util/AssetUtil.h"
#include "editor/thumbnails/ThumbnailCache.h"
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

    void MaterialEditorMode::Enter()
    {
        PreviewEditorMode::Enter();
        if (IsShaderAsset())
        {
            m_RequestedShader = m_Asset->m_Path;
        }
    }

    std::optional<render::preview::PreviewScene> MaterialEditorMode::CreateScene()
    {
        m_PreviewDirty = false;
        if (IsShaderAsset())
        {
            m_ShaderPreview = render::preview::CreateShaderPreviewInstance(std::static_pointer_cast<asset::Shader>(m_Asset));
        }
        const auto material = GetMaterial();
        m_MaterialPath = material ? material->m_Path : std::string{};
        if (!material || !HasShaders(material->GetVertShaders()) || !HasShaders(material->GetFragShaders()))
        {
            return std::nullopt;
        }

        std::shared_ptr<render::MaterialInstance> preview = m_ShaderPreview;
        if (m_Asset->GetReflectType() == render::MaterialInstance::GetReflection())
        {
            preview = std::make_shared<render::MaterialInstance>(*std::static_pointer_cast<render::MaterialInstance>(m_Asset));
        }
        else if (!preview)
        {
            preview = std::make_shared<render::MaterialInstance>(asset::AssetReference<render::Material>(m_MaterialPath));
        }
        auto scene = render::preview::CreateMaterialPreviewScene(preview);
        if (scene)
        {
            m_PreviewVertexBuffer = scene->meshes.front().vertexBuffer;
        }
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
        if (IsShaderAsset())
        {
            root.onSelected = [this]() { m_RequestedShader = m_Asset->m_Path; };
        }
        else if (const auto material = GetMaterial())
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
        if (!m_RequestedShader.empty() && OpenShader(m_RequestedShader))
        {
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

    bool MaterialEditorMode::OpenShader(const std::string& shaderPath)
    {
        StoreShaderText();

        const auto shader = asset::AssetReference<asset::Shader>(shaderPath).GetAsset();
        if (!shader)
        {
            return true;
        }

        const bool isGraph = shader->GetReflectType() == asset::GraphShader::GetReflection();
        if (m_ShaderWindow && m_WindowIsGraph != isGraph)
        {
            CloseShader();
            return false;
        }

        auto& document = s_Documents[shaderPath];
        if (document.text == document.savedText)
        {
            const char* extension = isGraph ? ".sgraph" : ".ssl";
            document.isGraph = isGraph;
            document.sourcePath = shader->m_SourcePath.empty()
                ? asset::util::GetSourcePath(shaderPath, extension)
                : shader->m_SourcePath;
            std::string text = io::VFS::Get().ReadText(document.sourcePath).c_str();
            if (!isGraph)
            {
                text = se::ui::util::SanitiseCodeText(text);
            }
            else if (const auto graph = asset::shader::graph::ParseShaderGraph(text))
            {
                text = asset::shader::graph::SerialiseShaderGraph(*graph);
            }
            if (text != document.savedText)
            {
                document.error.clear();
            }
            document.savedText = text;
            document.text = text;
        }

        if (!m_ShaderWindow)
        {
            const auto onSave = [this]() { m_SaveRequested = true; };
            const auto onClose = [this]() { m_CloseRequested = true; };
            if (isGraph)
            {
                m_ShaderWindow = std::make_unique<ui::GraphShaderEditorWindow>(m_Editor, onSave, onClose);
            }
            else
            {
                m_ShaderWindow = std::make_unique<ui::ShaderEditorWindow>(m_Editor, onSave, onClose);
            }
            m_WindowIsGraph = isGraph;
            m_ShaderWindow->ConstructUI();
            m_Editor->ShowViewportDocument(m_ShaderWindow->GetWindow());
        }
        m_OpenShader = shaderPath;
        m_ShaderWindow->Open(document.text);
        return true;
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

        if (!IsShaderAsset())
        {
            PreviewEditorMode::Save();
        }
    }

    std::string MaterialEditorMode::SaveShader(const std::string& shaderPath, const ShaderDocument& document)
    {
        std::string error = {};
        std::optional<asset::shader::graph::ShaderGraph> graph = {};
        std::optional<asset::Shader> compiled = {};
        if (document.isGraph)
        {
            graph = asset::shader::graph::ParseShaderGraph(document.text);
            if (!graph)
            {
                return "The shader graph could not be read";
            }
            compiled = asset::shader::graph::CompileShaderGraph(*graph, error);
        }
        else
        {
            compiled = asset::shader::ShaderCompiler::CompileShaderSource(document.text, error);
        }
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

        if (IsShaderAsset() && !render::preview::IsShaderPreviewLit(*candidate))
        {
            desc.fragShaders.resize(1);
        }

        auto* renderer = render::Renderer::Get<render::Renderer>();
        if (!IsShaderAsset() || m_PreviewVertexBuffer)
        {
            error = renderer->ValidateMaterial(desc, m_PreviewVertexBuffer);
            if (!error.empty())
            {
                return FirstErrorLine(error);
            }
        }

        renderer->WaitForIdle();
        *shader = *candidate;
        if (graph)
        {
            std::static_pointer_cast<asset::GraphShader>(shader)->m_Graph = *graph;
        }
        shader->IncrementRevision();
        asset::builder::AssetBuilder::ProcessAsset(document.sourcePath, shaderPath);
        if (graph)
        {
            m_Editor->GetThumbnailCache().Invalidate(shaderPath);
        }
        m_PreviewDirty = IsShaderAsset();
        return {};
    }

    bool MaterialEditorMode::NeedsRebuild() const
    {
        const auto material = GetMaterial();
        return m_PreviewDirty || m_MaterialPath != (material ? material->m_Path : std::string{});
    }

    math::Vec3 MaterialEditorMode::GetCameraRot() const
    {
        return { 0.f, std::numbers::pi_v<float>, 0.f };
    }

    bool MaterialEditorMode::IsShaderAsset() const
    {
        return m_Asset->GetReflectType() == asset::GraphShader::GetReflection();
    }

    std::shared_ptr<render::Material> MaterialEditorMode::GetMaterial() const
    {
        if (IsShaderAsset())
        {
            return m_ShaderPreview ? m_ShaderPreview->GetMaterial() : nullptr;
        }
        if (m_Asset->GetReflectType() == render::MaterialInstance::GetReflection())
        {
            return std::static_pointer_cast<render::MaterialInstance>(m_Asset)->GetMaterial();
        }
        return std::static_pointer_cast<render::Material>(m_Asset);
    }
}
