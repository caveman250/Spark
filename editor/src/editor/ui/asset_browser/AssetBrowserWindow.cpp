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
#include "engine/ui/util/ScrollBoxUtil.h"
#include "engine/ui/util/TreeViewUtil.h"
#include "engine/ui/util/WindowUtil.h"
#include "editor/ui/Style.h"
#include "editor/ui/profiler/util/ProfilerWidgetUtil.h"
#include "editor/ui/util/ButtonUtil.h"

namespace se::editor::ui::asset_browser
{
    static constexpr float SearchWidth = 220.f;
    static constexpr float SearchMargin = 4.f;
    static constexpr float ViewModeButtonWidth = 28.f;
    static constexpr float ViewModeIconSize = 14.f;
    static constexpr float ViewModeWidth = ViewModeButtonWidth * 2.f;
    static constexpr float TreeDividerX = 202.f;
    static constexpr float PathBarDividerY = 37.f;
    static constexpr float DividerSize = 2.f;
    static constexpr float PathIconSize = 16.f;
    static constexpr float PathIconY = 7.f;
    static constexpr float PathTextY = 7.f;
    static constexpr float ItemCountMargin = 6.f;

    static se::ui::components::RectTransformComponent* AddDivider(const ecs::Id& parent, const se::ui::Anchors& anchors)
    {
        auto* world = Application::Get()->GetWorld();
        const ecs::Id entity = world->CreateEntity(Application::Get()->GetEditor()->GetEditorScene(), "Divider");
        auto* rect = world->AddComponent<se::ui::components::RectTransformComponent>(entity);
        rect->anchors = anchors;
        world->AddComponent<se::ui::components::WidgetComponent>(entity);
        const auto& colour = style::DividerColour;
        world->AddComponent<se::ui::components::ImageComponent>(entity)->materialInstance =
            profiler::util::CreateBarMaterial({ colour.x, colour.y, colour.z });
        world->AddChild(parent, entity);
        return rect;
    }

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

        auto* treeDivider = AddDivider(contentArea, { .left = 0.f, .right = 0.f, .top = 0.f, .bottom = 1.f });
        treeDivider->minX = TreeDividerX;
        treeDivider->maxX = TreeDividerX + DividerSize;
        auto* pathBarDivider = AddDivider(contentArea, { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 0.f });
        pathBarDivider->minX = TreeDividerX + DividerSize;
        pathBarDivider->minY = PathBarDividerY;
        pathBarDivider->maxY = PathBarDividerY + DividerSize;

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
                    .treeViewRect = treeViewRect,
                    .icon = "/engine_assets/textures/editor_folder.sass"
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

        m_PathBarBox = world->CreateEntity(editor->GetEditorScene(), "Path Bar");
        auto pathBarRect = world->AddComponent<se::ui::components::RectTransformComponent>(m_PathBarBox);
        pathBarRect->anchors = { 0.f, 1.f, 0.f, 1.f };
        pathBarRect->minX = 5;
        pathBarRect->maxX = SearchWidth + ViewModeWidth + SearchMargin * 3.f;
        world->AddComponent<se::ui::components::WidgetComponent>(m_PathBarBox);
        auto horBox = world->AddComponent<se::ui::components::HorizontalBoxComponent>(m_PathBarBox);
        horBox->spacing = 10;
        world->AddChild(pathBarBG, m_PathBarBox);
        CreateSearchBar(world, pathBarBG);
        CreateViewModeButtons(pathBarBG);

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
                    .fontSize = style::FontSize,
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

        CreatePathBar();
        RebuildFiles();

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
        UpdateItemCount();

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
            world->AddComponent<se::ui::components::GridBoxComponent>(m_FileContainer)->spacing = 8;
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
        UpdateViewModeButtons();

        CreateFileContainer();
        RebuildFiles();
    }

    void AssetBrowserWindow::CreateViewModeButtons(const ecs::Id& parent)
    {
        auto* world = Application::Get()->GetWorld();
        const ecs::Id background = world->CreateEntity(Application::Get()->GetEditor()->GetEditorScene(), "View Mode");
        auto* rect = world->AddComponent<se::ui::components::RectTransformComponent>(background);
        rect->anchors = { .left = 1.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        rect->minX = ViewModeWidth + SearchMargin;
        rect->maxX = rect->minY = rect->maxY = SearchMargin;
        world->AddComponent<se::ui::components::WidgetComponent>(background);
        world->AddComponent<se::ui::components::ImageComponent>(background)->materialInstance =
            std::make_shared<render::MaterialInstance>("/engine_assets/materials/editor_card.sass");
        world->AddChild(parent, background);

        const auto createButton = [this, &background](const std::string& name, const FileViewMode viewMode, const float left)
        {
            const ecs::Id button = util::CreateButton({
                .parent = background,
                .name = name,
                .anchors = { .left = left, .right = left + 0.5f, .top = 0.f, .bottom = 1.f },
                .onClick = [this, viewMode]
                {
                    if (viewMode != m_ViewMode)
                    {
                        SetViewMode(viewMode);
                    }
                }
            });
            util::SetButtonIcon(util::AddButtonIcon(button, ViewModeIconSize), viewMode == FileViewMode::Grid
                ? "/engine_assets/textures/editor_view_grid.sass"
                : "/engine_assets/textures/editor_view_list.sass");
            return button;
        };
        m_GridButton = createButton("Grid View Button", FileViewMode::Grid, 0.f);
        m_ListButton = createButton("List View Button", FileViewMode::List, 0.5f);
        UpdateViewModeButtons();
    }

    void AssetBrowserWindow::UpdateViewModeButtons() const
    {
        for (const auto& [entity, viewMode] : { std::pair(m_GridButton, FileViewMode::Grid), std::pair(m_ListButton, FileViewMode::List) })
        {
            const auto material = std::make_shared<render::MaterialInstance>("/engine_assets/materials/editor_button.sass");
            if (viewMode != m_ViewMode)
            {
                const math::Vec4 transparent = { 0.f, 0.f, 0.f, 0.f };
                material->SetUniform("fill_color", 1, &transparent);
                material->SetUniform("border_color", 1, &transparent);
            }
            Application::Get()->GetWorld()->GetComponent<se::ui::components::ButtonComponent>(entity)->material = material;
        }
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
        m_Search = util::CreateSearchField(parent, "Search this folder");
        const auto rect = world->GetComponent<se::ui::components::RectTransformComponent>(m_Search.background);
        rect->anchors = { .left = 1.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        rect->maxX = ViewModeWidth + SearchMargin * 2.f;
        rect->minX = rect->maxX + SearchWidth;
        rect->minY = rect->maxY = SearchMargin;
    }

    void AssetBrowserWindow::UpdateSearch()
    {
        const std::string filter = util::UpdateSearchField(m_Search);
        if (filter != m_SearchFilter)
        {
            m_SearchFilter = filter;
            RebuildFiles();
        }
    }

    void AssetBrowserWindow::ClearSearch()
    {
        m_SearchFilter = {};
        util::ClearSearchField(m_Search);
    }

    void AssetBrowserWindow::CreatePathBar()
    {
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
            CreatePathButton(lhs, cumulativePath, style::StatusColour);
            CreatePathSeparator();
        }

        cumulativePath += '/';
        cumulativePath += path;
        CreatePathButton(path, cumulativePath, style::TextColour);
        m_ItemCount = CreatePathText({}, style::SecondaryTextColour);
        Application::Get()->GetWorld()->GetComponent<se::ui::components::RectTransformComponent>(m_ItemCount)->minX = ItemCountMargin;
    }

    ecs::Id AssetBrowserWindow::CreatePathItem(const std::string& name)
    {
        auto* world = Application::Get()->GetWorld();
        const ecs::Id entity = world->CreateEntity(Application::Get()->GetEditor()->GetEditorScene(), name);
        world->AddComponent<se::ui::components::RectTransformComponent>(entity);
        world->AddComponent<se::ui::components::WidgetComponent>(entity);
        world->AddChild(m_PathBarBox, entity);
        m_PathBarItems.push_back(entity);
        return entity;
    }

    ecs::Id AssetBrowserWindow::CreatePathText(const std::string& value, const math::Vec3& colour)
    {
        auto* world = Application::Get()->GetWorld();
        const ecs::Id item = CreatePathItem("Path Item");
        const ecs::Id entity = world->CreateEntity(Application::Get()->GetEditor()->GetEditorScene(), "Path Item Text");
        auto* text = world->AddComponent<se::ui::components::TextComponent>(entity);
        text->font = style::FontPath;
        text->fontSize = style::FontSize;
        text->text = value;
        text->textColour = colour;
        text->wrap = se::ui::text::WrapMode::None;
        auto* rect = world->AddComponent<se::ui::components::RectTransformComponent>(entity);
        rect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        rect->minY = PathTextY;
        world->AddComponent<se::ui::components::WidgetComponent>(entity);
        world->AddChild(item, entity);
        return entity;
    }

    void AssetBrowserWindow::CreatePathButton(const std::string& name, const std::string& path, const math::Vec3& colour)
    {
        auto* world = Application::Get()->GetWorld();
        const ecs::Id item = world->GetParent(CreatePathText(name, colour));
        const ecs::Id entity = world->CreateEntity(Application::Get()->GetEditor()->GetEditorScene(), "Button");
        world->AddComponent<se::ui::components::RectTransformComponent>(entity)->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        world->AddComponent<se::ui::components::WidgetComponent>(entity)->visibility = se::ui::Visibility::Hidden;
        auto* button = world->AddComponent<se::ui::components::ButtonComponent>(entity);
        world->AddChild(item, entity);
        button->onReleased.Subscribe([this, path](input::MouseButton, bool)
        {
            SetActiveFolder(path, false);
        });
    }

    void AssetBrowserWindow::CreatePathSeparator()
    {
        auto* world = Application::Get()->GetWorld();
        const ecs::Id item = CreatePathItem("Separator");
        const ecs::Id icon = util::AddButtonIcon(item, PathIconSize);
        util::SetButtonIcon(icon, "/engine_assets/textures/editor_chevron_collapsed.sass");
        auto* rect = world->GetComponent<se::ui::components::RectTransformComponent>(icon);
        rect->anchors = { .left = 0.f, .right = 0.f, .top = 0.f, .bottom = 0.f };
        rect->minX = 0.f;
        rect->maxX = PathIconSize;
        rect->minY = PathIconY;
        rect->maxY = PathIconY + PathIconSize;
    }

    void AssetBrowserWindow::UpdateItemCount() const
    {
        auto* world = Application::Get()->GetWorld();
        const size_t count = m_FileWidgets.size();
        world->GetComponent<se::ui::components::TextComponent>(m_ItemCount)->text = std::format("{} {}", count, count == 1 ? "item" : "items");
        world->GetComponent<se::ui::components::RectTransformComponent>(m_PathBarBox)->needsLayout = true;
    }
}
