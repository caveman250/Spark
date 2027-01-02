#include "MaterialEditorMode.h"

#include "editor/Editor.h"
#include "editor/Transactions.h"
#include "editor/ui/GraphShaderEditorWindow.h"
#include "editor/ui/ShaderEditorWindow.h"
#include "engine/asset/shader/GraphShader.h"
#include "engine/asset/shader/graph/ShaderGraphCompiler.h"
#include "engine/asset/shader/graph/ShaderGraphNodes.h"
#include "engine/asset/builder/AssetBuilder.h"
#include "engine/asset/shader/Shader.h"
#include "engine/asset/shader/compiler/ShaderCompiler.h"
#include "engine/asset/util/AssetUtil.h"
#include "engine/input/InputComponent.h"
#include "engine/string/util/StringUtil.h"
#include "editor/thumbnails/ThumbnailCache.h"
#include "engine/io/VFS.h"
#include "engine/render/Material.h"
#include "engine/render/Renderer.h"
#include "engine/ui/util/CodeEditorUtil.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/TitleBarComponent.h"
#include "engine/ui/components/WindowComponent.h"
#include "engine/ui/util/WindowUtil.h"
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
        if (CanEditShaders())
        {
            m_CurrentLists = m_ValidLists = m_SavedLists = GetShaderLists(*GetMaterial());
        }
        PreviewEditorMode::Enter();
        if (IsShaderAsset())
        {
            m_RequestedShader = m_Asset->m_Path;
        }
        else if (CanEditShaders())
        {
            ShowEmptyDocument();
        }
    }

    std::optional<render::preview::PreviewScene> MaterialEditorMode::CreateScene()
    {
        if (IsShaderAsset())
        {
            return std::nullopt;
        }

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

    static std::string GetShaderIcon(const asset::Shader& shader)
    {
        return shader.GetReflectType() == asset::GraphShader::GetReflection() ?
            "/engine_assets/textures/editor_shader_graph.sass" : "/engine_assets/textures/editor_shader.sass";
    }

    std::optional<ui::AssetOutlineItem> MaterialEditorMode::CreateOutline()
    {
        const auto closeShader = [this]() { m_CloseRequested = true; };
        ui::AssetOutlineItem root = {
            .name = m_Asset->GetName(),
            .icon = IsShaderAsset() ? GetShaderIcon(static_cast<const asset::Shader&>(*m_Asset)) : "/engine_assets/textures/editor_material.sass"
        };
        if (!IsShaderAsset())
        {
            root.onSelected = closeShader;
        }
        if (const auto material = GetMaterial())
        {
            root.children.push_back(CreateShaderItem("Vertex Shaders", asset::ShaderType::Vertex, material->GetVertShaders()));
            root.children.push_back(CreateShaderItem("Fragment Shaders", asset::ShaderType::Fragment, material->GetFragShaders()));
        }
        if (!m_ShaderListError.empty())
        {
            root.children.push_back({ .name = "Not applied: " + m_ShaderListError });
        }
        return root;
    }

    ui::AssetOutlineItem MaterialEditorMode::CreateShaderItem(const std::string& name, const asset::ShaderType type, const ShaderList& shaders)
    {
        ui::AssetOutlineItem item = { .name = name, .icon = "/engine_assets/textures/editor_folder.sass" };
        if (CanEditShaders())
        {
            item.contextOptions = { { "Add Shader", [this, type]() { m_PickerRequest = type; } } };
            item.onChildMoved = [this, type](const size_t from, const size_t to) { MoveShader(type, from, to); };
        }
        for (size_t i = 0; i < shaders.size(); ++i)
        {
            ui::AssetOutlineItem child = { .name = "None", .icon = "/engine_assets/textures/editor_shader.sass" };
            if (shaders[i].IsSet())
            {
                const std::string path = shaders[i].GetAssetPath();
                child.name = std::filesystem::path(path).stem().string();
                child.key = path;
                if (const auto& shader = shaders[i].GetAsset())
                {
                    child.icon = GetShaderIcon(*shader);
                }
                child.selectable = CanEditShaders();
                if (CanEditShaders())
                {
                    child.onSelected = [this, path]() { m_RequestedShader = path; };
                }
            }
            if (CanEditShaders())
            {
                child.contextOptions = { { "Remove", [this, type, i]() { RemoveShader(type, i); } } };
            }
            item.children.push_back(std::move(child));
        }
        return item;
    }

    MaterialEditorMode::ShaderLists MaterialEditorMode::GetShaderLists(const render::Material& material)
    {
        return { material.GetVertShaders(), material.GetFragShaders() };
    }

    bool MaterialEditorMode::CanEditShaders() const
    {
        return m_Asset->GetReflectType() == render::Material::GetReflection();
    }

    void MaterialEditorMode::SetShaderLists(const ShaderLists& lists)
    {
        const auto material = GetMaterial();
        Transactions::Get()->PushAction([material, lists]()
        {
            material->SetShaders(lists.vert, lists.frag);
        },
        [material, previous = GetShaderLists(*material)]()
        {
            material->SetShaders(previous.vert, previous.frag);
        });
    }

    void MaterialEditorMode::RemoveShader(const asset::ShaderType type, const size_t index)
    {
        auto lists = GetShaderLists(*GetMaterial());
        auto& shaders = type == asset::ShaderType::Vertex ? lists.vert : lists.frag;
        if (index < shaders.size())
        {
            shaders.erase(shaders.begin() + static_cast<std::ptrdiff_t>(index));
            SetShaderLists(lists);
        }
    }

    void MaterialEditorMode::MoveShader(const asset::ShaderType type, const size_t from, size_t to)
    {
        auto lists = GetShaderLists(*GetMaterial());
        auto& shaders = type == asset::ShaderType::Vertex ? lists.vert : lists.frag;
        if (to > from)
        {
            --to;
        }
        if (from >= shaders.size() || to >= shaders.size() || from == to)
        {
            return;
        }

        const auto shader = shaders[from];
        shaders.erase(shaders.begin() + static_cast<std::ptrdiff_t>(from));
        shaders.insert(shaders.begin() + static_cast<std::ptrdiff_t>(to), shader);
        SetShaderLists(lists);
    }

    void MaterialEditorMode::OpenShaderPicker(const asset::ShaderType type)
    {
        const auto lists = GetShaderLists(*GetMaterial());
        const auto& shaders = type == asset::ShaderType::Vertex ? lists.vert : lists.frag;

        std::vector<ui::SearchPopupEntry> entries = {};
        for (const auto& path : asset::util::GetAssetPathsOfType(asset::Shader::GetReflection()))
        {
            const bool used = std::ranges::any_of(shaders, [&path](const auto& shader) { return shader.GetAssetPath() == path; });
            const auto shader = asset::AssetReference<asset::Shader>(path).GetAsset();
            if (!used && shader && shader->GetType() == type)
            {
                entries.push_back({ .label = asset::util::AssetNameFromPath(path), .value = path });
            }
        }
        std::ranges::sort(entries, {}, [](const ui::SearchPopupEntry& entry) { return string::util::ToLower(entry.label); });

        const auto* input = Application::Get()->GetWorld()->GetSingletonComponent<input::InputComponent>();
        m_PickerType = type;
        m_ShaderPicker = ui::OpenSearchPopup(std::move(entries), { input->mouseX, input->mouseY });
    }

    void MaterialEditorMode::UpdateShaderPicker()
    {
        if (const auto picked = ui::UpdateSearchPopup(m_ShaderPicker))
        {
            auto lists = GetShaderLists(*GetMaterial());
            auto& shaders = m_PickerType == asset::ShaderType::Vertex ? lists.vert : lists.frag;
            shaders.emplace_back(*picked);
            SetShaderLists(lists);
        }

        if (m_PickerRequest)
        {
            OpenShaderPicker(*m_PickerRequest);
            m_PickerRequest.reset();
        }
    }

    void MaterialEditorMode::ApplyShaderLists()
    {
        const auto material = GetMaterial();
        m_CurrentLists = GetShaderLists(*material);
        material->AddShaderDefaults();

        m_ShaderListError = ValidateShaderLists();
        if (m_ShaderListError.empty())
        {
            m_ValidLists = m_CurrentLists;
            material->PushState();
            RequestRebuild();
        }
        else
        {
            debug::Log::Error("The shaders of {} were not applied: {}", material->m_Path, m_ShaderListError);
        }
        RefreshOutline();
    }

    std::string MaterialEditorMode::ValidateShaderLists() const
    {
        const auto material = GetMaterial();
        if (!HasShaders(material->GetVertShaders()))
        {
            return "a vertex shader is needed";
        }
        if (!HasShaders(material->GetFragShaders()))
        {
            return "a fragment shader is needed";
        }

        const auto preview = std::make_shared<render::MaterialInstance>(asset::AssetReference<render::Material>(material->m_Path));
        const auto scene = render::preview::CreateMaterialPreviewScene(preview);
        if (!scene)
        {
            return {};
        }

        auto* renderer = render::Renderer::Get<render::Renderer>();
        return FirstErrorLine(renderer->ValidateMaterial(material->CreateDesc(), scene->meshes.front().vertexBuffer));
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

        if (CanEditShaders())
        {
            UpdateShaderPicker();
            if (GetShaderLists(*GetMaterial()) != m_CurrentLists)
            {
                ApplyShaderLists();
            }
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
            UpdateNodeProperties();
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
        if (CanEditShaders())
        {
            m_Editor->HideViewportDocument();
            DestroyEmptyDocument();
        }
        if (CanEditShaders())
        {
            if (m_ShaderPicker.isOpen && *m_ShaderPicker.isOpen)
            {
                Application::Get()->GetWorld()->DestroyEntity(m_ShaderPicker.root);
            }
            m_ShaderPicker = {};

            if (!m_ShaderListError.empty())
            {
                GetMaterial()->SetShaders(m_ValidLists.vert, m_ValidLists.frag);
                debug::Log::Error("Discarded the shader changes to {}: {}", m_Asset->m_Path, m_ShaderListError);
                m_ShaderListError.clear();
            }
        }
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
            const std::function<void()> onClose = IsShaderAsset()
                ? std::function<void()>([this]() { RequestExit(); })
                : std::function<void()>([this]() { m_CloseRequested = true; });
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
            if (isGraph)
            {
                auto* graphWindow = static_cast<ui::GraphShaderEditorWindow*>(m_ShaderWindow.get());
                ShowShaderOutline(std::make_unique<ui::ShaderOutlineWindow>(m_Editor, graphWindow, onClose));
                if (!IsShaderAsset())
                {
                    m_NodePropertiesWindow = std::make_unique<ui::PropertiesWindow>(m_Editor);
                    m_NodePropertiesWindow->ConstructUI();
                    m_Editor->SplitRightPanel(m_NodePropertiesWindow->GetWindow());
                }
                m_NodePropertiesKey.clear();
                auto& propertiesWindow = m_NodePropertiesWindow ? *m_NodePropertiesWindow : m_Editor->GetPropertiesWindow();
                m_ShaderVariables = std::make_unique<ui::ShaderVariablesPanel>(m_Editor, graphWindow);
                m_ShaderVariables->ConstructUI(propertiesWindow.GetFooter());
            }
            m_Editor->ShowViewportDocument(m_ShaderWindow->GetWindow(), !IsShaderAsset());
            DestroyEmptyDocument();
        }
        m_OpenShader = shaderPath;
        if (isGraph)
        {
            auto& cache = m_NodePropertyCaches[shaderPath];
            if (!cache)
            {
                cache = std::make_shared<ui::ShaderNodePropertyCache>();
            }
            static_cast<ui::GraphShaderEditorWindow*>(m_ShaderWindow.get())->SetPropertyCache(cache);
        }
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
        HideShaderOutline();
        CloseNodeProperties();
        if (IsShaderAsset())
        {
            m_Editor->HideViewportDocument();
        }
        else
        {
            ShowEmptyDocument();
        }
        m_ShaderWindow->DestroyUI();
        m_ShaderWindow = nullptr;
        m_OpenShader.clear();
    }

    void MaterialEditorMode::UpdateNodeProperties()
    {
        if (!m_WindowIsGraph)
        {
            return;
        }

        auto* graphWindow = static_cast<ui::GraphShaderEditorWindow*>(m_ShaderWindow.get());
        auto [key, properties] = graphWindow->GetSelectionProperties(m_NodePropertiesKey);
        auto& window = m_NodePropertiesWindow ? *m_NodePropertiesWindow : m_Editor->GetPropertiesWindow();
        if (key != m_NodePropertiesKey)
        {
            m_NodePropertiesKey = key;
            window.SetTarget(std::move(properties));
        }
        if (m_NodePropertiesWindow)
        {
            m_NodePropertiesWindow->Update();
        }
        if (m_ShaderVariables)
        {
            m_ShaderVariables->Update();
        }
    }

    void MaterialEditorMode::CloseNodeProperties()
    {
        if (!m_WindowIsGraph)
        {
            return;
        }

        if (m_ShaderVariables)
        {
            m_ShaderVariables->DestroyUI();
            m_ShaderVariables = nullptr;
        }

        if (m_NodePropertiesWindow)
        {
            m_Editor->UnsplitRightPanel();
            m_NodePropertiesWindow->DestroyUI();
            m_NodePropertiesWindow = nullptr;
        }
        else
        {
            m_Editor->GetPropertiesWindow().SetTarget({});
        }
        m_NodePropertiesKey.clear();
    }

    void MaterialEditorMode::ShowEmptyDocument()
    {
        se::ui::components::RectTransformComponent* windowTransform;
        se::ui::components::WindowComponent* windowComp;
        se::ui::components::TitleBarComponent* titleBarComp;
        ecs::Id contentArea;
        ecs::Id titleArea;
        m_EmptyDocument = se::ui::util::CreateWindow(&windowTransform,
                                                     &windowComp,
                                                     &titleBarComp,
                                                     contentArea,
                                                     titleArea,
                                                     "",
                                                     m_Editor->GetEditorScene(),
                                                     {});
        windowTransform->anchors = { 0.f, 0.f, 0.f, 0.f };
        m_Editor->ShowViewportDocument(m_EmptyDocument);
    }

    void MaterialEditorMode::DestroyEmptyDocument()
    {
        if (m_EmptyDocument != ecs::InvalidEntity)
        {
            Application::Get()->GetWorld()->DestroyEntity(m_EmptyDocument);
            m_EmptyDocument = ecs::InvalidEntity;
        }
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

        std::vector<asset::AssetReference<asset::Shader>> shaders = {};
        if (IsShaderAsset())
        {
            shaders.emplace_back(m_Asset->m_Path);
        }
        else if (const auto material = GetMaterial())
        {
            shaders = material->GetVertShaders();
            shaders.insert(shaders.end(), material->GetFragShaders().begin(), material->GetFragShaders().end());
        }

        for (const auto& shader : shaders)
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

        if (CanEditShaders() && GetShaderLists(*GetMaterial()) != m_SavedLists)
        {
            ApplyShaderLists();
            if (!m_ShaderListError.empty())
            {
                return;
            }
            m_SavedLists = m_CurrentLists;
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

        auto* renderer = render::Renderer::Get<render::Renderer>();
        if (!IsShaderAsset() && m_ShaderListError.empty() && HasShaders(GetMaterial()->GetVertShaders()) && HasShaders(GetMaterial()->GetFragShaders()))
        {
            auto desc = GetMaterial()->CreateDesc();
            std::ranges::replace(desc.vertShaders, shader, candidate);
            std::ranges::replace(desc.fragShaders, shader, candidate);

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
        m_Editor->GetThumbnailCache().Invalidate(shaderPath);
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

    bool MaterialEditorMode::IsShaderAsset() const
    {
        return m_Asset->GetReflectType() == asset::Shader::GetReflection() ||
            m_Asset->GetReflectType() == asset::GraphShader::GetReflection();
    }

    std::shared_ptr<render::Material> MaterialEditorMode::GetMaterial() const
    {
        if (IsShaderAsset())
        {
            return nullptr;
        }
        if (m_Asset->GetReflectType() == render::MaterialInstance::GetReflection())
        {
            return std::static_pointer_cast<render::MaterialInstance>(m_Asset)->GetMaterial();
        }
        return std::static_pointer_cast<render::Material>(m_Asset);
    }
}
