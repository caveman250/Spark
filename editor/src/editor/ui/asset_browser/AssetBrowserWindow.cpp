#include "engine/asset/builder/AssetBuilder.h"
#include "engine/asset/shader/graph/ShaderGraphNodes.h"
#include "engine/asset/util/AssetUtil.h"
#include "AssetBrowserWindow.h"

#include "AssetBrowserUtil.h"
#include "FileWidget.h"
#include "engine/Application.h"
#include "engine/asset/AssetManager.h"
#include "engine/ecs/SceneSaveData.h"
#include "engine/ecs/components/RootComponent.h"
#include "engine/input/InputComponent.h"
#include "engine/io/VFS.h"
#include "engine/particles/ParticleSystem.h"
#include "engine/render/MaterialInstance.h"
#include "engine/string/util/StringUtil.h"
#include "engine/ui/components/TreeViewComponent.h"
#include "engine/ui/components/ButtonComponent.h"
#include "engine/ui/components/EditableTextComponent.h"
#include "engine/ui/components/GridBoxComponent.h"
#include "engine/ui/components/HorizontalBoxComponent.h"
#include "engine/ui/components/VerticalBoxComponent.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/ui/components/MouseInputComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/TextComponent.h"
#include "engine/ui/components/TitleBarComponent.h"
#include "engine/ui/components/TreeNodeComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/components/WindowComponent.h"
#include "engine/ui/util/ContextMenuUtil.h"
#include "engine/ui/util/EditableTextUtil.h"
#include "engine/ui/util/ScrollBoxUtil.h"
#include "engine/ui/util/TreeViewUtil.h"
#include "engine/ui/util/WindowUtil.h"

namespace se::editor::ui::asset_browser
{
    static constexpr float SearchWidth = 220.f;
    static constexpr float SearchMargin = 4.f;
    static constexpr int SearchFontSize = 14;
    static constexpr float ViewModeButtonWidth = 30.f;
    static constexpr float ViewModeIconSize = 16.f;

    void AssetBrowserWindow::ConstructUI()
    {
        auto app = Application::Get();
        auto world = app->GetWorld();
        auto editor = app->GetEditor();
        auto assetManager = asset::AssetManager::Get();

        se::ui::components::RectTransformComponent* windowTransform;
        se::ui::components::WindowComponent* windowComp;
        se::ui::components::TitleBarComponent* titleBarComp;
        ecs::Id contentArea;
        ecs::Id titleArea;
        m_Window = se::ui::util::CreateWindow(&windowTransform,
                                              &windowComp,
                                              &titleBarComp,
                                              contentArea,
                                              titleArea,
                                              "Asset Browser",
                                              editor->GetEditorScene());
        windowTransform->anchors = { 0.f, 0.f, 0.f, 0.f };
        windowTransform->minX = 20;
        windowTransform->maxX = 850;
        windowTransform->minY = 390;
        windowTransform->maxY = 700;

        ecs::Id verticalBoxEntity = world->CreateEntity(editor->GetEditorScene(), "AssetBrowser Container");
        auto* verticalBoxRect = world->AddComponent<se::ui::components::RectTransformComponent>(verticalBoxEntity);
        verticalBoxRect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        verticalBoxRect->minX = 5;
        verticalBoxRect->minY = 5;
        verticalBoxRect->maxX = 5;
        verticalBoxRect->maxY = 5;
        world->AddComponent<se::ui::components::WidgetComponent>(verticalBoxEntity);
        world->AddChild(contentArea, verticalBoxEntity);

        auto treeViewBG = world->CreateEntity(editor->GetEditorScene(), "Grid Box BG");
        auto* treeViewRect = world->AddComponent<se::ui::components::RectTransformComponent>(treeViewBG);
        treeViewRect->anchors = { 0.f, 0.f, 0.f, 1.f };
        treeViewRect->maxX = 195;
        auto treeViewBGImage = world->AddComponent<se::ui::components::ImageComponent>(treeViewBG);
        auto bgMaterial = assetManager->GetAsset<render::Material>("/engine_assets/materials/editor_asset_browser_bg.sass");
        treeViewBGImage->materialInstance = std::make_shared<render::MaterialInstance>(bgMaterial);
        world->AddChild(verticalBoxEntity, treeViewBG);

        se::ui::components::RectTransformComponent* transformComp = nullptr;
        se::ui::components::TreeViewComponent* treeViewComp = nullptr;
        auto treeView = se::ui::util::CreateTreeView(&treeViewComp, &transformComp, editor->GetEditorScene());
        transformComp->anchors = { 0.f, 1.f, 0.f, 1.f };
        transformComp->maxX = 7;
        world->AddChild(treeViewBG, treeView);

        for (const auto& mount: io::VFS::Get().GetMounts())
        {
            if (mount.visibleInEditor)
            {
                se::ui::util::TreeNodeParams params = {
                    .treeViewEntity = treeView,
                    .parentNode = treeView,
                    .name = mount.vfsPath,
                    .scene = editor->GetEditorScene(),
                    .treeViewRect = treeViewRect
                };
                se::ui::util::NewTreeNode treeNode = se::ui::util::InsertTreeNode(params);
                treeNode.text->text = mount.vfsPath;
                if (mount.vfsPath == "/assets")
                {
                    world->GetComponent<se::ui::components::TreeViewComponent>(treeView)->selectedNodes = { treeNode.entity };
                }
                treeNode.treeNode->onSelected.Subscribe([this, &mount]()
                {
                    SetActiveFolder(mount.vfsPath, false);
                });
            }
        }

        auto pathBarBG = world->CreateEntity(editor->GetEditorScene(), "Path Bar BG");
        auto* pathBarBGRect = world->AddComponent<se::ui::components::RectTransformComponent>(pathBarBG);
        pathBarBGRect->anchors = { 0.f, 1.f, 0.f, 0.f };
        pathBarBGRect->maxY = 30;
        pathBarBGRect->minX = 200;
        auto pathBarBGImage = world->AddComponent<se::ui::components::ImageComponent>(pathBarBG);
        pathBarBGImage->materialInstance = std::make_shared<render::MaterialInstance>(bgMaterial);
        world->AddChild(verticalBoxEntity, pathBarBG);

        auto font = assetManager->GetAsset<asset::Font>("/engine_assets/fonts/CascadiaCode.sass");
        m_PathBarBox = world->CreateEntity(editor->GetEditorScene(), "Path Bar");
        auto pathBarRect = world->AddComponent<se::ui::components::RectTransformComponent>(m_PathBarBox);
        pathBarRect->anchors = { 0.f, 1.f, 0.f, 1.f };
        pathBarRect->minX = 5;
        pathBarRect->maxX = SearchWidth + ViewModeButtonWidth + SearchMargin * 3.f;
        world->AddComponent<se::ui::components::WidgetComponent>(m_PathBarBox);
        auto horBox = world->AddComponent<se::ui::components::HorizontalBoxComponent>(m_PathBarBox);
        horBox->spacing = 5;
        world->AddChild(pathBarBG, m_PathBarBox);
        CreateSearchBar(world, pathBarBG);
        CreateViewModeButton(world, pathBarBG);

        m_GridBG = world->CreateEntity(editor->GetEditorScene(), "Grid Box BG");
        auto* gridBGRect = world->AddComponent<se::ui::components::RectTransformComponent>(m_GridBG);
        gridBGRect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        gridBGRect->minY = 35;
        gridBGRect->minX = 200;
        auto gridBGImage = world->AddComponent<se::ui::components::ImageComponent>(m_GridBG);
        gridBGImage->materialInstance = std::make_shared<render::MaterialInstance>(bgMaterial);
        auto gridMouseInput = world->AddComponent<se::ui::components::MouseInputComponent>(m_GridBG);
        gridMouseInput->buttonMask = std::to_underlying(se::input::MouseButton::Right);
        world->AddChild(verticalBoxEntity, m_GridBG);

        auto scrollBox = ::se::ui::util::CreateScrollBox(editor->GetEditorScene());
        world->AddChild(m_GridBG, scrollBox.scrollBoxEntity);

        m_ScrollView = scrollBox.scrollViewEntity;
        CreateFileContainer();

        SetActiveFolder("/assets", false);
    }

    void AssetBrowserWindow::DestroyUI()
    {
    }

    void AssetBrowserWindow::Update()
    {
        ToolWindow::Update();
        UpdateSearch();

        const auto world = Application::Get()->GetWorld();
        const auto inputComp = world->GetSingletonComponent<input::InputComponent>();
        const auto gridMouseInput = world->GetComponent<se::ui::components::MouseInputComponent>(m_GridBG);
        for (const auto& event: gridMouseInput->mouseEvents)
        {
            if (event.state == input::KeyState::Up)
            {
                se::ui::util::ContextMenuParams params = {
                    .fontSize = 14,
                    .mousePos = { inputComp->mouseX, inputComp->mouseY },
                    .scene = Application::Get()->GetEditor()->GetEditorScene()
                };
                params.AddOption("Create Scene", [this]()
                {
                    const std::string fileName = m_ActiveFolder + "/new_scene.sass";
                    asset::AssetManager::Get()->CreateDataAsset<ecs::SceneSaveData>(fileName);
                    SetActiveFolder(m_ActiveFolder, false);
                    SelectFile(fileName);
                });
                params.AddOption("Create Material", [this]()
                {
                    const std::string fileName = m_ActiveFolder + "/new_material.sass";
                    asset::AssetManager::Get()->CreateDataAsset<render::Material>(fileName);
                    SetActiveFolder(m_ActiveFolder, false);
                    SelectFile(fileName);
                });
                params.AddOption("Create Material Instance", [this]()
                {
                    const std::string fileName = m_ActiveFolder + "/new_material_instance.sass";
                    asset::AssetManager::Get()->CreateDataAsset<render::MaterialInstance>(fileName);
                    SetActiveFolder(m_ActiveFolder, false);
                    SelectFile(fileName);
                });
                const auto createShader = [this](const std::string& baseName, const std::string& extension, const std::string& source)
                {
                    auto& vfs = io::VFS::Get();
                    std::string fileName;
                    std::string sourcePath;
                    int index = 1;
                    do
                    {
                        const auto suffix = index == 1 ? std::string{} : std::to_string(index);
                        fileName = std::format("{}/{}{}.sass", m_ActiveFolder, baseName, suffix);
                        sourcePath = asset::util::GetSourcePath(fileName, extension);
                        index++;
                    }
                    while (vfs.Exists(sourcePath) || vfs.Exists(fileName));

                    vfs.WriteText(sourcePath, source);
                    asset::builder::AssetBuilder::ProcessAsset(sourcePath, fileName);
                    SetActiveFolder(m_ActiveFolder, false);
                    SelectFile(fileName);
                };
                const auto createGraphShader = [createShader](const asset::ShaderType stage)
                {
                    createShader("new_graph_shader", ".sgraph",
                                 asset::shader::graph::SerialiseShaderGraph(asset::shader::graph::CreateDefaultShaderGraph(stage)));
                };
                params.AddOption("Create Vertex Shader", [createShader]()
                {
                    createShader("new_vertex_shader", ".ssl", R"(SSL_VERTEX

port(VertexPos) in vec3 inPos;
port(VertexUV) in vec2 inUV;
port(VertexNormal) in vec3 inNormal;

port(FinalVertexPos) out vec4 outPos;
port(FragmentNormalCameraSpace) out vec3 outNormal;
port(FragmentUV) out vec2 outUV;
port(FragmentWorldPos) out vec3 outWorldPos;

uniform internal mat4 model;
uniform internal mat4 view;
uniform internal mat4 proj;

void main()
{
    vec4 worldPos = model * vec4(inPos, 1.0);
    outWorldPos = worldPos.xyz;

    mat4 MVP = proj * view * model;
    outPos = MVP * vec4(inPos, 1.0);

    vec4 cameraSpaceNormal = view * model * vec4(inNormal, 0);
    outNormal = cameraSpaceNormal.xyz;

    outUV = inUV;
}
)");
                });
                params.AddOption("Create Fragment Shader", [createShader]()
                {
                    createShader("new_fragment_shader", ".ssl", R"(SSL_FRAGMENT

port(FragColor) out vec4 color;

void main()
{
    color = vec4(1.0, 1.0, 1.0, 1.0);
}
)");
                });
                params.AddOption("Create Vertex Graph Shader", [createGraphShader]() { createGraphShader(asset::ShaderType::Vertex); });
                params.AddOption("Create Fragment Graph Shader", [createGraphShader]() { createGraphShader(asset::ShaderType::Fragment); });
                params.AddOption("Create Prefab", [this]()
                {
                    const std::string fileName = m_ActiveFolder + "/new_prefab.sass";
                    std::shared_ptr<ecs::Prefab> prefab = asset::AssetManager::Get()->CreateDataAsset<ecs::Prefab>(fileName);
                    ecs::PrefabEntity& entity = prefab->m_Entities.emplace_back();
                    entity.entity = 1;
                    entity.name = "Root";
                    entity.flags = 0;
                    entity.children = {};
                    static ecs::components::RootComponent rootTemplate = {};
                    entity.components = { &rootTemplate };
                    Application::Get()->GetEditor()->SaveAsset(prefab);
                    SetActiveFolder(m_ActiveFolder, false);
                    SelectFile(fileName);
                });
                params.AddOption("Create Particle System", [this]()
                {
                    const std::string fileName = m_ActiveFolder + "/new_particle_system.sass";
                    const auto system = asset::AssetManager::Get()->CreateDataAsset<particles::ParticleSystem>(fileName);
                    system->m_Emitters.emplace_back();
                    Application::Get()->GetEditor()->SaveAsset(system);
                    SetActiveFolder(m_ActiveFolder, false);
                    SelectFile(fileName);
                });
                params.AddOption("Create Folder", [this]()
                {
                    const std::string folderName = m_ActiveFolder + "/new_folder";
                    io::VFS::Get().CreateFolder(folderName);
                    SetActiveFolder(m_ActiveFolder, false);
                });

                se::ui::util::CreateContextMenu(params);
            }
        }

        for (const auto& file : m_FileWidgets)
        {
            file->Update();
        }
    }

    void AssetBrowserWindow::SetActiveFolder(const std::string& activeFolder, const bool setSelection)
    {
        auto world = Application::Get()->GetWorld();
        if (activeFolder != m_ActiveFolder)
        {
            ClearSearch();
        }
        m_ActiveFolder = activeFolder;

        for (const auto& child: m_PathBarItems)
        {
            world->DestroyEntity(child);
        }
        m_PathBarItems.clear();

        RebuildFiles();

        CreatePathBar("/engine_assets/fonts/CascadiaCode.sass");

        if (setSelection)
        {
            const auto firstFile = std::ranges::find_if(m_FileWidgets, [](const auto& widget) { return !widget->GetFile().isDirectory; });
            if (firstFile != m_FileWidgets.end())
            {
                SelectFile((*firstFile)->GetFile().fullPath);
            }
        }
    }

    void AssetBrowserWindow::RebuildFiles()
    {
        auto world = Application::Get()->GetWorld();
        for (const auto& fileWidget : m_FileWidgets)
        {
            world->DestroyEntity(fileWidget->GetId());
        }
        m_FileWidgets.clear();
        Application::Get()->GetEditor()->GetThumbnailCache().CancelPending();

        auto& vfs = io::VFS::Get();
        const bool searching = !m_SearchFilter.empty();
        const std::string filter = string::util::ToLower(m_SearchFilter);
        std::vector<io::VFSFile> files = {};
        vfs.ForEachFile(m_ActiveFolder, searching, [&files, &filter](const io::VFSFile& file)
        {
            if (file.extension == "json" || file.fileName.starts_with("."))
            {
                return;
            }

            if (string::util::ToLower(file.fileName).contains(filter))
            {
                files.push_back(file);
            }
        }, false, !searching);

        if (searching)
        {
            std::ranges::sort(files, {}, [](const io::VFSFile& file) { return string::util::ToLower(file.fileName); });
        }

        for (const auto& file : files)
        {
            AddFileWidget(file);
        }

        world->GetComponent<se::ui::components::RectTransformComponent>(m_FileContainer)->needsLayout = true;
        world->GetComponent<se::ui::components::RectTransformComponent>(m_ScrollView)->needsLayout = true;
    }

    void AssetBrowserWindow::CreateFileContainer()
    {
        auto world = Application::Get()->GetWorld();
        const auto editor = Application::Get()->GetEditor();

        m_FileContainer = world->CreateEntity(editor->GetEditorScene(), "File Container");
        const auto rect = world->AddComponent<se::ui::components::RectTransformComponent>(m_FileContainer);
        rect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        if (m_ViewMode == FileViewMode::Grid)
        {
            world->AddComponent<se::ui::components::GridBoxComponent>(m_FileContainer)->spacing = 5;
        }
        else
        {
            world->AddComponent<se::ui::components::VerticalBoxComponent>(m_FileContainer);
        }
        world->AddComponent<se::ui::components::WidgetComponent>(m_FileContainer);
        world->AddChild(m_ScrollView, m_FileContainer);
    }

    void AssetBrowserWindow::SetViewMode(const FileViewMode viewMode)
    {
        auto world = Application::Get()->GetWorld();
        for (const auto& fileWidget : m_FileWidgets)
        {
            world->DestroyEntity(fileWidget->GetId());
        }
        m_FileWidgets.clear();
        world->DestroyEntity(m_FileContainer);

        m_ViewMode = viewMode;
        SetViewModeIcon();

        CreateFileContainer();
        RebuildFiles();
    }

    void AssetBrowserWindow::SetViewModeIcon()
    {
        const asset::AssetReference<asset::Texture> icon = m_ViewMode == FileViewMode::Grid
            ? "/engine_assets/textures/editor_view_list.sass"
            : "/engine_assets/textures/editor_view_grid.sass";
        const auto image = Application::Get()->GetWorld()->GetComponent<se::ui::components::ImageComponent>(m_ViewModeIcon);
        image->materialInstance->SetUniform("Texture", 1, &icon);
    }

    void AssetBrowserWindow::CreateViewModeButton(ecs::World* world, const ecs::Id& parent)
    {
        const auto editor = Application::Get()->GetEditor();

        const auto buttonEntity = world->CreateEntity(editor->GetEditorScene(), "View Mode Button");
        const auto rect = world->AddComponent<se::ui::components::RectTransformComponent>(buttonEntity);
        rect->anchors = { .left = 1.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        rect->maxX = SearchWidth + SearchMargin * 2.f;
        rect->minX = rect->maxX + ViewModeButtonWidth;
        rect->minY = rect->maxY = SearchMargin;
        world->AddComponent<se::ui::components::ImageComponent>(buttonEntity);
        const auto button = world->AddComponent<se::ui::components::ButtonComponent>(buttonEntity);
        button->image = "/engine_assets/textures/editor_panel_button.sass";
        button->hoveredImage = "/engine_assets/textures/editor_panel_button_hovered.sass";
        button->pressedImage = "/engine_assets/textures/editor_button_pressed.sass";
        button->onReleased.Subscribe([this](const input::MouseButton mouseButton, bool)
        {
            if (mouseButton == input::MouseButton::Left)
            {
                SetViewMode(m_ViewMode == FileViewMode::Grid ? FileViewMode::List : FileViewMode::Grid);
            }
        });
        world->AddChild(parent, buttonEntity);

        m_ViewModeIcon = world->CreateEntity(editor->GetEditorScene(), "View Mode Icon");
        const auto iconRect = world->AddComponent<se::ui::components::RectTransformComponent>(m_ViewModeIcon);
        iconRect->anchors = { .left = 0.5f, .right = 0.5f, .top = 0.5f, .bottom = 0.5f };
        iconRect->minX = iconRect->minY = -ViewModeIconSize / 2.f;
        iconRect->maxX = iconRect->maxY = ViewModeIconSize / 2.f;
        world->AddComponent<se::ui::components::WidgetComponent>(m_ViewModeIcon);
        world->AddComponent<se::ui::components::ImageComponent>(m_ViewModeIcon)->materialInstance =
            std::make_shared<render::MaterialInstance>(
                asset::AssetManager::Get()->GetAsset<render::Material>("/engine_assets/materials/ui_alpha_texture.sass"));
        SetViewModeIcon();
        world->AddChild(buttonEntity, m_ViewModeIcon);
    }

    void AssetBrowserWindow::AddFileWidget(const io::VFSFile& file)
    {
        const auto fileWidget = FileWidget::CreateFileWidget(file, std::static_pointer_cast<AssetBrowserWindow>(shared_from_this()), m_ViewMode);
        if (fileWidget->GetId() != ecs::InvalidEntity)
        {
            Application::Get()->GetWorld()->AddChild(m_FileContainer, fileWidget->GetId());
            m_FileWidgets.push_back(fileWidget);
        }
    }

    void AssetBrowserWindow::CreateSearchBar(ecs::World* world, const ecs::Id& parent)
    {
        const auto editor = Application::Get()->GetEditor();

        const auto background = world->CreateEntity(editor->GetEditorScene(), "Asset Search Background");
        const auto backgroundRect = world->AddComponent<se::ui::components::RectTransformComponent>(background);
        backgroundRect->anchors = { .left = 1.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        backgroundRect->minX = SearchWidth + SearchMargin;
        backgroundRect->maxX = SearchMargin;
        backgroundRect->minY = backgroundRect->maxY = SearchMargin;
        world->AddComponent<se::ui::components::WidgetComponent>(background);
        world->AddComponent<se::ui::components::ImageComponent>(background)->materialInstance =
            std::make_shared<render::MaterialInstance>("/engine_assets/materials/editor_darkbg.sass");
        world->AddChild(parent, background);

        const auto placeholder = world->CreateEntity(editor->GetEditorScene(), "Asset Search Placeholder");
        const auto placeholderText = world->AddComponent<se::ui::components::TextComponent>(placeholder);
        placeholderText->font = "/engine_assets/fonts/CascadiaCode.sass";
        placeholderText->fontSize = SearchFontSize;
        placeholderText->textColour = { 0.5f };
        placeholderText->text = "Search";
        const auto placeholderRect = world->AddComponent<se::ui::components::RectTransformComponent>(placeholder);
        placeholderRect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        placeholderRect->minX = 6;
        placeholderRect->minY = 4;
        world->AddComponent<se::ui::components::WidgetComponent>(placeholder);
        world->AddChild(background, placeholder);
        m_SearchPlaceholder = placeholder;

        const auto search = se::ui::util::CreateEditableText(world, "/engine_assets/fonts/CascadiaCode.sass", SearchFontSize, editor->GetEditorScene());
        m_SearchText = search.entity;
        search.text->wrap = se::ui::text::WrapMode::Crop;
        search.text->onCancelled.Subscribe([this]()
        {
            const auto text = Application::Get()->GetWorld()->GetComponent<se::ui::components::EditableTextComponent>(m_SearchText);
            text->text = {};
            text->editText = {};
        });
        const auto searchRect = world->AddComponent<se::ui::components::RectTransformComponent>(search.entity);
        searchRect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        searchRect->minX = searchRect->maxX = 6;
        searchRect->minY = 4;
        world->AddChild(background, search.entity);
    }

    void AssetBrowserWindow::UpdateSearch()
    {
        auto world = Application::Get()->GetWorld();
        const auto text = world->GetComponent<se::ui::components::EditableTextComponent>(m_SearchText);
        const std::string& filter = text->inEditMode ? text->editText : text->text;

        world->GetComponent<se::ui::components::TextComponent>(m_SearchPlaceholder)->text =
            filter.empty() && !text->inEditMode ? "Search" : "";

        if (filter != m_SearchFilter)
        {
            m_SearchFilter = filter;
            RebuildFiles();
        }
    }

    void AssetBrowserWindow::ClearSearch()
    {
        m_SearchFilter = {};
        const auto text = Application::Get()->GetWorld()->GetComponent<se::ui::components::EditableTextComponent>(m_SearchText);
        text->text = {};
        text->editText = {};
        text->caretPosition = 0;
        text->selectionStart = text->selectionEnd = -1;
    }

    void AssetBrowserWindow::CreatePathBar(const asset::AssetReference<asset::Font>& font)
    {
        auto app = Application::Get();
        auto world = app->GetWorld();
        auto editor = app->GetEditor();

        std::string cumulativePath = { };
        std::string lhs, rhs;
        std::string path = m_ActiveFolder;
        while (string::util::Split(path, lhs, rhs, '/', false))
        {
            path = rhs;
            if (lhs.size() == 0 && rhs.size() > 0)
            {
                continue;
            }
            cumulativePath += '/';
            cumulativePath += lhs;
            CreatePathItem(world, lhs, cumulativePath, font);

            auto separatorEntity = world->CreateEntity(editor->GetEditorScene(), "Separator");
            auto separatorText = world->AddComponent<se::ui::components::TextComponent>(separatorEntity);
            separatorText->font = font;
            separatorText->fontSize = 18;
            separatorText->text = "/";
            separatorText->alignment = se::ui::text::Alignment::Center;
            auto separatorRect = world->AddComponent<se::ui::components::RectTransformComponent>(separatorEntity);
            separatorRect->anchors = { .left = 0.f, .right = 0.f, .top = 0.f, .bottom = 1.f };
            world->AddComponent<se::ui::components::WidgetComponent>(separatorEntity);
            world->AddChild(m_PathBarBox, separatorEntity);

            m_PathBarItems.push_back(separatorEntity);
        }

        cumulativePath += '/';
        cumulativePath += path;
        CreatePathItem(world, path, cumulativePath, font);

        auto horBox = world->GetComponent<se::ui::components::RectTransformComponent>(m_PathBarBox);
        horBox->needsLayout = true;
    }

    void AssetBrowserWindow::CreatePathItem(ecs::World* world,
                                            const std::string& name,
                                            const std::string& path,
                                            const asset::AssetReference<asset::Font>& font)
    {
        const auto app = Application::Get();
        const auto editor = app->GetEditor();

        const ecs::Id pathItemEntity = world->CreateEntity(editor->GetEditorScene(), "Path Item");
        world->AddComponent<se::ui::components::RectTransformComponent>(pathItemEntity);
        world->AddComponent<se::ui::components::WidgetComponent>(pathItemEntity);

        world->AddChild(m_PathBarBox, pathItemEntity);

        const ecs::Id buttonEntity = world->CreateEntity(editor->GetEditorScene(), "Button");
        const auto buttonRect = world->AddComponent<se::ui::components::RectTransformComponent>(buttonEntity);
        buttonRect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        const auto buttonWidget = world->AddComponent<se::ui::components::WidgetComponent>(buttonEntity);
        buttonWidget->visibility = se::ui::Visibility::Hidden;
        const auto button = world->AddComponent<se::ui::components::ButtonComponent>(buttonEntity);
        button->onReleased.Subscribe([this, path](input::MouseButton, bool)
        {
            SetActiveFolder(path, false);
        });

        const auto labelEntity = world->CreateEntity(editor->GetEditorScene(), "Path Item Text");
        const auto labelText = world->AddComponent<se::ui::components::TextComponent>(labelEntity);
        labelText->font = font;
        labelText->fontSize = 18;
        labelText->text = name;
        labelText->alignment = se::ui::text::Alignment::Center;
        const auto textRect = world->AddComponent<se::ui::components::RectTransformComponent>(labelEntity);
        textRect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        world->AddComponent<se::ui::components::WidgetComponent>(labelEntity);
        world->AddChild(pathItemEntity, labelEntity);
        world->AddChild(pathItemEntity, buttonEntity);

        m_PathBarItems.push_back(pathItemEntity);
    }
}
