#include "Editor.h"
#include "editor/ui/util/OutlineLayoutUtil.h"

#include "EditorShortcutsManager.h"
#include "Transactions.h"
#include "../generated/Classes.generated.h"
#include "../generated/Systems.generated.h"
#include "components/EditorCameraComponent.h"
#include "engine/ecs/components/RootComponent.h"
#include "engine/Application.h"
#include "engine/asset/AssetManager.h"
#include "engine/asset/builder/AssetBuilder.h"
#include "engine/asset/meta/MetaDataManager.h"
#include "engine/asset/util/AssetUtil.h"
#include "engine/camera/ActiveCameraComponent.h"
#include "engine/ecs/Prefab.h"
#include "engine/ecs/SceneSaveData.h"
#include "engine/ecs/components/MeshComponent.h"
#include "engine/ecs/components/TransformComponent.h"
#include "engine/geo/Plane.h"
#include "engine/geo/util/CollisionUtil.h"
#include "engine/input/InputComponent.h"
#include "engine/io/VFS.h"
#include "engine/project/ProjectSettings.h"
#include "engine/render/Renderer.h"
#include "engine/render/singleton_components/MeshRenderComponent.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/ui/components/KeyInputComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/SplitViewComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/components/WindowComponent.h"
#include "engine/ui/util/SplitViewUtil.h"
#include "systems/EditorShortcutsSystem.h"
#include "ui/PackageLogWindow.h"
#include "ui/ProjectSettingsWindow.h"
#include "ui/StatusBarWindow.h"
#include "ui/ToolbarWindow.h"
#include "ui/profiler/ProfilerWindow.h"
#include "ui/util/MenuBarUtil.h"
#include "util/PackageUtil.h"
#include "util/ViewportUtil.h"
#include "platform/Architecture.h"

namespace se::editor
{
    void Editor::Init()
    {
        auto world = Application::Get()->GetWorld();

        editor_InitClassReflection();
        editor_InitSystems(world);

        LoadPrefs();

        m_StartupManager.RunStartupTasks();

        OnViewportSizeChanged(1280, 720);

        m_EditorScene = world->CreateScene("Editor");
        m_ModeManager.Init(this);

        m_OutlineWindow = new ui::OutlineWindow(this);
        m_OutlineWindow->ConstructUI();

        m_PropertiesWindow = new ui::PropertiesWindow(this);
        m_PropertiesWindow->ConstructUI();

        m_ViewportWindow = new ui::ViewportWindow(this, [this](int x, int y)
        {
            auto window = Application::Get()->GetWindow();
            const float reciprocal = 1.f / window->GetContentScale();
            OnViewportSizeChanged(static_cast<int>(x * reciprocal), static_cast<int>(y * reciprocal));
        });
        m_ViewportWindow->ConstructUI();

        m_AssetBrowserWindow = std::make_shared<ui::asset_browser::AssetBrowserWindow>(this);
        m_AssetBrowserWindow->ConstructUI();

        ecs::Id splitView1 = se::ui::util::AddSplitView(m_EditorScene,
            m_OutlineWindow->GetWindow(),
            m_ViewportWindow->GetWindow(),
            se::ui::components::SplitViewDirection::Horizontal,
            m_SplitViewSlider0,
            [this](float val)
            {
                m_SplitViewSlider0 = val;
                SavePrefs();
            });

        m_LeftSplitView = splitView1;
        m_LeftPanel = m_OutlineWindow->GetWindow();

        ecs::Id splitView2 = se::ui::util::AddSplitView(m_EditorScene,
            splitView1,
            m_AssetBrowserWindow->GetWindow(),
            se::ui::components::SplitViewDirection::Vertical,
            m_SplitViewSlider1,
            [this](float val)
            {
                m_SplitViewSlider1 = val;
                SavePrefs();
            });

        ecs::Id rootSplitView = se::ui::util::AddSplitView(m_EditorScene,
            splitView2,
            m_PropertiesWindow->GetWindow(),
            se::ui::components::SplitViewDirection::Horizontal,
            m_SplitViewSlider2,
            [this](float val)
            {
                m_SplitViewSlider2 = val;
                SavePrefs();
            });

        m_ContentSplitView = splitView2;
        m_RootSplitView = rootSplitView;

        m_ToolbarWindow = new ui::ToolbarWindow(this);
        m_ToolbarWindow->ConstructUI();

        const float menuBarHeight = CreateMainMenuBar(ui::ToolbarWindow::Height);
        auto* rootRect = world->GetComponent<se::ui::components::RectTransformComponent>(rootSplitView);
        rootRect->minY = ui::ToolbarWindow::Height + menuBarHeight;
        rootRect->maxY = ui::StatusBarWindow::Height;

        m_StatusBarWindow = new ui::StatusBarWindow(this);
        m_StatusBarWindow->ConstructUI();

        //Create camera
        m_Camera = world->CreateEntity(GetEditorScene(), "Editor Camera");
        world->AddComponent<components::EditorCameraComponent>(m_Camera);
        auto transform = world->AddComponent<ecs::components::TransformComponent>(m_Camera);
        transform->pos = m_EditorCameraPos;
        transform->rot = m_EditorCameraRot;

        CreateEditorPlane();

        EditorShortcutsManager::RegisterShortcuts();

    }

    void Editor::InitStandaloneProfiler()
    {
        auto* world = Application::Get()->GetWorld();
        m_StandaloneProfiler = true;

        editor_InitClassReflection();
        world->RegisterSystem<systems::EditorShortcutsSystem>();
        world->CreateEngineSystem<systems::EditorShortcutsSystem>();

        m_StartupManager.RunStartupTasks();

        OnViewportSizeChanged(1280, 720);

        m_EditorScene = world->CreateScene("Editor");
        m_ModeManager.Init(this);

        m_ProfilerWindow = new ui::profiler::ProfilerWindow(this, true);
        m_ProfilerWindow->ConstructUI();

        EditorShortcutsManager::RegisterStandaloneShortcuts();
    }

    void Editor::InitWithoutUI()
    {
        m_HasUI = false;
        m_GameMode = true;
        editor_InitClassReflection();
        m_EditorScene = Application::Get()->GetWorld()->CreateScene("Editor");
    }

    void Editor::Update()
    {
        if (!m_HasUI)
        {
            return;
        }

        if (m_StandaloneProfiler)
        {
            m_ProfilerWindow->Update();
            const auto* shortcuts = Application::Get()->GetWorld()->GetSingletonComponent<singleton_components::EditorShortcutsComponent>();
            for (const auto& func : shortcuts->pendingShortcuts)
            {
                func();
            }
            return;
        }

        UpdatePackaging();

        if (m_DefaultMapPending)
        {
            m_DefaultMapPending = false;
            LoadDefaultMap();
        }

        auto* meshRenderComp = Application::Get()->GetWorld()->GetSingletonComponent<render::singleton_components::MeshRenderComponent>();
        meshRenderComp->invalidatedMeshAssets.clear();

        m_ModeManager.Update();

        std::erase_if(m_SelectedEntities, [](const ecs::Id& entity)
        {
            return !Application::Get()->GetWorld()->IsAlive(entity);
        });

        if (m_ForceSelection ||
            m_SelectedEntities != m_LastSelectedEntities ||
            m_SelectedAsset != m_LastSelectedAsset ||
            m_SelectedSingletonComp != m_LastSelectedSingletonComp)
        {
            m_LastSelectedEntities = m_SelectedEntities;
            m_LastSelectedAsset = m_SelectedAsset;
            m_LastSelectedSingletonComp = m_SelectedSingletonComp;
            m_ForceSelection = false;

            m_PropertiesWindow->RebuildProperties();
            for (const auto& [id, window] : m_PinnedPropertiesWindows)
            {
                window->RebuildProperties();
            }
        }

        m_GizmoManager.Update();
        m_PropertiesWindow->Update();
        std::erase_if(m_PinnedPropertiesWindows, [this](const auto& pinned)
        {
            const auto& [id, window] = pinned;
            const auto* asset = std::get_if<std::shared_ptr<asset::Asset>>(&window->GetTarget());
            const bool closed = std::ranges::contains(m_ClosedPropertiesWindows, id) ||
                (asset && !io::VFS::Get().Exists((*asset)->m_Path));
            if (closed)
            {
                window->DestroyUI();
            }
            return closed;
        });
        m_ClosedPropertiesWindows.clear();
        for (const auto& [id, window] : m_PinnedPropertiesWindows)
        {
            window->Update();
        }
        m_ToolbarWindow->Update();
        if (!m_ViewportHidden)
        {
            m_ViewportWindow->Update();
        }
        m_AssetBrowserWindow->Update();
        m_OutlineWindow->Update();
        m_StatusBarWindow->Update();
        if (m_ProjectSettingsWindow)
        {
            m_ProjectSettingsWindow->Update();
        }
        if (m_ProfilerWindow)
        {
            m_ProfilerWindow->Update();
        }

        auto world = Application::Get()->GetWorld();
        if (!m_GameMode)
        {
            auto activeCamera = world->GetSingletonComponent<camera::ActiveCameraComponent>();
            auto planeModel = world->GetComponent<ecs::components::MeshComponent>(m_Plane);
            planeModel->visible = m_ModeManager.GetMode().ShowsGrid();
            if (planeModel->materialInstance)
            {
                planeModel->materialInstance->SetUniform("cameraPos", 1, &activeCamera->pos);
            }

            if (!m_ModeManager.IsEditingAsset())
            {
                m_EditorCameraPos = activeCamera->pos;
                m_EditorCameraRot = activeCamera->rot;
            }
        }

        const auto* shortcutsComp = world->GetSingletonComponent<singleton_components::EditorShortcutsComponent>();
        for (const auto& func : shortcutsComp->pendingShortcuts)
        {
            func();
        }
    }

    void Editor::Render()
    {
        auto* renderer = render::Renderer::Get<render::Renderer>();
        if (!m_HasUI)
        {
            m_OffscreenRenderGroup = renderer->GetDefaultRenderGroup();
            return;
        }

        m_OffscreenRenderGroup = renderer->AllocRenderGroup(render::RenderStage::Main3D, 0);
        renderer->SetFrameBuffer(m_OffscreenRenderGroup, m_FrameBuffer);
        renderer->Submit<render::commands::Clear>(m_OffscreenRenderGroup, true, true, math::Vec4(0.1f, 0.1f, 0.1f, 1.0f));

        if (m_ModeManager.IsEditingAsset())
        {
            m_AssetRenderGroup = renderer->AllocRenderGroup(render::RenderStage::Main3D, 0);
            renderer->SetFrameBuffer(m_AssetRenderGroup, m_AssetFrameBuffer);
            renderer->Submit<render::commands::Clear>(m_AssetRenderGroup, true, true, m_ModeManager.GetMode().GetClearColour());
            m_ModeManager.GetMode().Render(m_AssetRenderGroup);
        }

        m_ThumbnailCache.Render();
    }

    void Editor::Shutdown()
    {
        StopMultiplayer();
        if (m_ProfilerWindow)
        {
            m_ProfilerWindow->DestroyUI();
            delete m_ProfilerWindow;
            m_ProfilerWindow = nullptr;
        }
    }

    const ecs::Id& Editor::GetEditorScene() const
    {
        return m_EditorScene;
    }

    size_t Editor::GetActiveRenderGroup() const
    {
        return m_ModeManager.IsEditingAsset() ? m_AssetRenderGroup : m_OffscreenRenderGroup;
    }

    const render::FrameBufferHandle& Editor::GetActiveFrameBuffer() const
    {
        return m_ModeManager.IsEditingAsset() ? m_AssetFrameBuffer : m_FrameBuffer;
    }

    size_t Editor::GetRenderGroupForScene(const ecs::Id& scene) const
    {
        const bool inAssetView = scene == m_ModeManager.GetAssetScene() ||
            (scene == m_EditorScene && m_ModeManager.IsEditingAsset());
        return inAssetView ? m_AssetRenderGroup : m_OffscreenRenderGroup;
    }

    void Editor::SetCameraTransform(const math::Vec3& pos, const math::Vec3& rot) const
    {
        auto* transform = Application::Get()->GetWorld()->GetComponent<ecs::components::TransformComponent>(m_Camera);
        transform->pos = pos;
        transform->rot = rot;
    }

    void Editor::RestoreSceneCamera() const
    {
        SetCameraTransform(m_EditorCameraPos, m_EditorCameraRot);
    }

    void Editor::ShowLeftPanel(const ecs::Id& window)
    {
        auto* world = Application::Get()->GetWorld();
        world->AddChild(m_LeftSplitView, window);
        world->GetComponent<se::ui::components::WindowComponent>(window)->docked = true;
        world->GetComponent<se::ui::components::WidgetComponent>(m_LeftPanel)->visibility = se::ui::Visibility::Collapsed;
        world->GetComponent<se::ui::components::SplitViewComponent>(m_LeftSplitView)->entity1 = window;
        world->GetComponent<se::ui::components::RectTransformComponent>(m_LeftSplitView)->needsLayout = true;
    }

    bool Editor::SplitLeftPanel(const ecs::Id& window)
    {
        if (m_ViewportSplitView == ecs::InvalidEntity || m_PanelSplitView != ecs::InvalidEntity)
        {
            return false;
        }

        auto* world = Application::Get()->GetWorld();
        world->RemoveChild(m_ViewportSplitView, m_DocumentLeftPanel);
        m_PanelSplitView = se::ui::util::AddSplitView(m_EditorScene,
            m_DocumentLeftPanel,
            window,
            se::ui::components::SplitViewDirection::Vertical,
            m_PanelSliderPos,
            [this](float val)
            {
                m_PanelSliderPos = val;
            });
        world->AddChild(m_ViewportSplitView, m_PanelSplitView);
        world->GetComponent<se::ui::components::SplitViewComponent>(m_ViewportSplitView)->entity2 = m_PanelSplitView;
        world->GetComponent<se::ui::components::RectTransformComponent>(m_ViewportSplitView)->needsLayout = true;
        return true;
    }

    void Editor::UnsplitLeftPanel()
    {
        if (m_PanelSplitView == ecs::InvalidEntity)
        {
            return;
        }

        auto* world = Application::Get()->GetWorld();
        const ecs::Id window = world->GetComponent<se::ui::components::SplitViewComponent>(m_PanelSplitView)->entity2;
        world->RemoveChild(m_PanelSplitView, m_DocumentLeftPanel);
        world->RemoveChild(m_PanelSplitView, window);
        world->RemoveChild(m_ViewportSplitView, m_PanelSplitView);
        world->DestroyEntity(m_PanelSplitView);
        m_PanelSplitView = ecs::InvalidEntity;
        world->AddChild(m_ViewportSplitView, m_DocumentLeftPanel);
        world->GetComponent<se::ui::components::SplitViewComponent>(m_ViewportSplitView)->entity2 = m_DocumentLeftPanel;
        world->GetComponent<se::ui::components::RectTransformComponent>(m_ViewportSplitView)->needsLayout = true;
    }

    void Editor::SplitRightPanel(const ecs::Id& window)
    {
        if (m_RightSplitView != ecs::InvalidEntity)
        {
            return;
        }

        auto* world = Application::Get()->GetWorld();
        const ecs::Id properties = m_PropertiesWindow->GetWindow();
        world->RemoveChild(m_RootSplitView, properties);
        m_RightSplitView = se::ui::util::AddSplitView(m_EditorScene,
            properties,
            window,
            se::ui::components::SplitViewDirection::Vertical,
            m_RightSliderPos,
            [this](float val)
            {
                m_RightSliderPos = val;
            });
        world->AddChild(m_RootSplitView, m_RightSplitView);
        world->GetComponent<se::ui::components::SplitViewComponent>(m_RootSplitView)->entity2 = m_RightSplitView;
        world->GetComponent<se::ui::components::RectTransformComponent>(m_RootSplitView)->needsLayout = true;
    }

    void Editor::UnsplitRightPanel()
    {
        if (m_RightSplitView == ecs::InvalidEntity)
        {
            return;
        }

        auto* world = Application::Get()->GetWorld();
        const ecs::Id properties = m_PropertiesWindow->GetWindow();
        const ecs::Id window = world->GetComponent<se::ui::components::SplitViewComponent>(m_RightSplitView)->entity2;
        world->RemoveChild(m_RightSplitView, properties);
        world->RemoveChild(m_RightSplitView, window);
        world->RemoveChild(m_RootSplitView, m_RightSplitView);
        world->DestroyEntity(m_RightSplitView);
        m_RightSplitView = ecs::InvalidEntity;
        world->AddChild(m_RootSplitView, properties);
        world->GetComponent<se::ui::components::SplitViewComponent>(m_RootSplitView)->entity2 = properties;
        world->GetComponent<se::ui::components::RectTransformComponent>(m_RootSplitView)->needsLayout = true;
    }

    void Editor::OpenPropertiesWindow(ui::PropertiesTarget target)
    {
        const size_t id = m_NextPropertiesWindow++;
        auto window = std::make_unique<ui::PropertiesWindow>(this, [this, id]() { m_ClosedPropertiesWindows.push_back(id); });
        window->ConstructUI();
        auto* transform = Application::Get()->GetWorld()->GetComponent<se::ui::components::RectTransformComponent>(window->GetWindow());
        const float offset = 30.f * static_cast<float>(id % 8);
        transform->minX += offset - 400.f;
        transform->maxX += offset - 400.f;
        transform->minY += offset + 40.f;
        transform->maxY += offset + 40.f;
        window->SetTarget(std::move(target));
        m_PinnedPropertiesWindows.emplace_back(id, std::move(window));
    }

    void Editor::HideLeftPanel()
    {
        if (m_LeftPanelHidden)
        {
            return;
        }
        m_LeftPanelHidden = true;

        auto* world = Application::Get()->GetWorld();
        const ecs::Id viewport = m_ViewportWindow->GetWindow();
        world->RemoveChild(m_LeftSplitView, viewport);
        world->AddChild(m_ContentSplitView, viewport);
        world->GetComponent<se::ui::components::WidgetComponent>(m_LeftSplitView)->visibility = se::ui::Visibility::Collapsed;
        world->GetComponent<se::ui::components::SplitViewComponent>(m_ContentSplitView)->entity1 = viewport;
        world->GetComponent<se::ui::components::RectTransformComponent>(m_ContentSplitView)->needsLayout = true;
    }

    void Editor::ShowViewportDocument(const ecs::Id& window, const bool showViewport)
    {
        auto* world = Application::Get()->GetWorld();
        if (m_ViewportDocument != ecs::InvalidEntity)
        {
            if (m_ViewportHidden)
            {
                return;
            }

            world->RemoveChild(m_LeftSplitView, m_ViewportDocument);
            world->AddChild(m_LeftSplitView, window);
            world->GetComponent<se::ui::components::WindowComponent>(window)->docked = true;
            world->GetComponent<se::ui::components::SplitViewComponent>(m_LeftSplitView)->entity2 = window;
            world->GetComponent<se::ui::components::RectTransformComponent>(m_LeftSplitView)->needsLayout = true;
            m_ViewportDocument = window;
            return;
        }

        const ecs::Id viewport = m_ViewportWindow->GetWindow();
        m_ViewportDocument = window;
        if (!showViewport)
        {
            m_ViewportHidden = true;
            world->GetComponent<se::ui::components::WidgetComponent>(viewport)->visibility = se::ui::Visibility::Collapsed;
            world->AddChild(m_LeftSplitView, window);
            world->GetComponent<se::ui::components::SplitViewComponent>(m_LeftSplitView)->entity2 = window;
            world->GetComponent<se::ui::components::RectTransformComponent>(m_LeftSplitView)->needsLayout = true;
            return;
        }
        auto* leftSplit = world->GetComponent<se::ui::components::SplitViewComponent>(m_LeftSplitView);
        m_DocumentLeftPanel = leftSplit->entity1;
        world->RemoveChild(m_LeftSplitView, m_DocumentLeftPanel);
        world->RemoveChild(m_LeftSplitView, viewport);
        m_ViewportSplitView = se::ui::util::AddSplitView(m_EditorScene,
            viewport,
            m_DocumentLeftPanel,
            se::ui::components::SplitViewDirection::Vertical,
            m_DocumentSliderPos,
            [this](float val)
            {
                m_DocumentSliderPos = val;
            });
        world->AddChild(m_LeftSplitView, m_ViewportSplitView);
        world->AddChild(m_LeftSplitView, window);
        leftSplit = world->GetComponent<se::ui::components::SplitViewComponent>(m_LeftSplitView);
        leftSplit->entity1 = m_ViewportSplitView;
        leftSplit->entity2 = window;
        world->GetComponent<se::ui::components::RectTransformComponent>(m_LeftSplitView)->needsLayout = true;
        m_ViewportWindow->SetToolbarVisible(false);
    }

    void Editor::HideViewportDocument()
    {
        if (m_ViewportDocument == ecs::InvalidEntity)
        {
            return;
        }

        auto* world = Application::Get()->GetWorld();
        const ecs::Id viewport = m_ViewportWindow->GetWindow();
        if (m_ViewportHidden)
        {
            m_ViewportHidden = false;
            world->RemoveChild(m_LeftSplitView, m_ViewportDocument);
            world->GetComponent<se::ui::components::WidgetComponent>(viewport)->visibility = se::ui::Visibility::Visible;
        }
        else
        {
            world->RemoveChild(m_ViewportSplitView, viewport);
            world->RemoveChild(m_ViewportSplitView, m_DocumentLeftPanel);
            world->RemoveChild(m_LeftSplitView, m_ViewportDocument);
            world->RemoveChild(m_LeftSplitView, m_ViewportSplitView);
            world->DestroyEntity(m_ViewportSplitView);
            world->AddChild(m_LeftSplitView, m_DocumentLeftPanel);
            world->AddChild(m_LeftSplitView, viewport);
            world->GetComponent<se::ui::components::SplitViewComponent>(m_LeftSplitView)->entity1 = m_DocumentLeftPanel;
            m_ViewportWindow->SetToolbarVisible(true);
        }
        world->GetComponent<se::ui::components::SplitViewComponent>(m_LeftSplitView)->entity2 = viewport;
        world->GetComponent<se::ui::components::RectTransformComponent>(m_LeftSplitView)->needsLayout = true;
        m_ViewportSplitView = ecs::InvalidEntity;
        m_ViewportDocument = ecs::InvalidEntity;
        m_DocumentLeftPanel = ecs::InvalidEntity;
    }

    void Editor::ShowOutline()
    {
        auto* world = Application::Get()->GetWorld();
        if (m_LeftPanelHidden)
        {
            m_LeftPanelHidden = false;
            const ecs::Id viewport = m_ViewportWindow->GetWindow();
            world->RemoveChild(m_ContentSplitView, viewport);
            world->AddChild(m_LeftSplitView, viewport);
            world->GetComponent<se::ui::components::WidgetComponent>(m_LeftSplitView)->visibility = se::ui::Visibility::Visible;
            world->GetComponent<se::ui::components::SplitViewComponent>(m_ContentSplitView)->entity1 = m_LeftSplitView;
            world->GetComponent<se::ui::components::RectTransformComponent>(m_ContentSplitView)->needsLayout = true;
        }
        const ecs::Id outline = m_OutlineWindow->GetWindow();
        world->GetComponent<se::ui::components::WidgetComponent>(outline)->visibility = se::ui::Visibility::Visible;
        world->GetComponent<se::ui::components::SplitViewComponent>(m_LeftSplitView)->entity1 = outline;
        world->GetComponent<se::ui::components::RectTransformComponent>(m_LeftSplitView)->needsLayout = true;
    }

    const ecs::Id& Editor::GetLoadedScene() const
    {
        return m_LoadedScene;
    }

    void Editor::LoadScene(const std::string& path)
    {
        m_ModeManager.ExitAssetMode();

        auto world = Application::Get()->GetWorld();
        if (m_LoadedScene != ecs::InvalidEntity)
        {
            world->UnloadScene(m_LoadedScene);
        }
        m_LoadedScene = world->LoadScene(path);

        // TODO clean this up.
        auto db = asset::binary::Database::Load(path, true);
        auto type = reflect::TypeResolver<ecs::SceneSaveData>::Get();
        ecs::SceneSaveData obj = {};
        auto root = db->GetRoot();
        type->Deserialize(&obj, root, {});

        m_EditorCameraPos = obj.m_EditorCameraPos;
        m_EditorCameraRot = obj.m_EditorCameraRot;

        auto* cameraTransform = world->GetComponent<ecs::components::TransformComponent>(m_Camera);
        cameraTransform->pos = m_EditorCameraPos;
        cameraTransform->rot = m_EditorCameraRot;

        m_ScenePath = path;
    }

    void Editor::LoadDefaultMap()
    {
        const auto& editorMap = project::ProjectSettings::Get().defaultEditorMap;
        if (editorMap.IsSet() && io::VFS::Get().Exists(editorMap.GetAssetPath()))
        {
            LoadScene(editorMap.GetAssetPath());
        }
    }

    const ecs::Id& Editor::GetSelectedEntity() const
    {
        static const ecs::Id s_NoEntity = ecs::InvalidEntity;
        return m_SelectedEntities.size() == 1 ? m_SelectedEntities.front() : s_NoEntity;
    }

    void Editor::SelectEntities(std::vector<ecs::Id> ids)
    {
        m_SelectedEntities = std::move(ids);
        m_SelectedSingletonComp = nullptr;
        m_SelectedAsset = nullptr;
    }

    void Editor::SelectEntity(const ecs::Id& id, bool force)
    {
        m_SelectedEntities.clear();
        if (id != ecs::InvalidEntity)
        {
            m_SelectedEntities.push_back(id);
        }
        m_SelectedSingletonComp = nullptr;
        m_SelectedAsset = nullptr;
        m_ForceSelection = force;
    }

    reflect::ObjectBase* Editor::GetSelectedSingletonComponent() const
    {
        return m_SelectedSingletonComp;
    }

    void Editor::SelectSingletonComponent(reflect::ObjectBase* comp, bool force)
    {
        m_SelectedEntities.clear();
        m_SelectedSingletonComp = comp;
        m_SelectedAsset = nullptr;
        m_ForceSelection = force;
    }

    void Editor::OnEntitiesChanged() const
    {
        if (m_OutlineWindow)
        {
            m_OutlineWindow->RebuildOutline();
        }
    }

    void Editor::Copy()
    {
        if (m_ModeManager.GetMode().Copy())
        {
            return;
        }

        if (GetSelectedEntity() != ecs::InvalidEntity)
        {
            m_EntityToCopy = GetSelectedEntity();
        }
    }

    void Editor::Cut()
    {
        if (m_ModeManager.GetMode().Cut())
        {
            return;
        }

        const ecs::Id selected = GetSelectedEntity();
        if (selected == ecs::InvalidEntity)
        {
            return;
        }

        auto world = Application::Get()->GetWorld();
        m_CutEntity = world->CreatePrefabFromEntity(selected);
        world->DestroyEntity(selected);
        m_SelectedEntities.clear();
        m_EntityToCopy = ecs::InvalidEntity;
    }

    void Editor::Paste()
    {
        if (m_ModeManager.GetMode().Paste())
        {
            return;
        }

        auto* world = Application::Get()->GetWorld();

        ecs::Id newEntity = {};
        if (m_EntityToCopy != ecs::InvalidEntity && world->IsAlive(m_EntityToCopy))
        {
            newEntity = world->DuplicateEntity(m_EntityToCopy);
        }
        else if (!m_CutEntity.m_Entities.empty())
        {
            newEntity = world->InstantiatePrefab(GetLoadedScene(), m_CutEntity).GetEntity();
        }

        if (newEntity != ecs::InvalidEntity)
        {
            if (auto* transform = world->GetComponent<ecs::components::TransformComponent>(newEntity))
            {
                auto ray = util::GetEditorMouseRay(world->GetSingletonComponent<input::InputComponent>(),
                                                    world->GetSingletonComponent<camera::ActiveCameraComponent>());
                geo::Plane plane = {
                    .normal = { 0.f, 1.f, 0.f },
                    .center = transform->pos
                };
                const auto hit = geo::util::RayCastPlane(ray, plane);
                if (hit.has_value())
                {
                    transform->pos = hit.value().intersectionPoint;
                }
            }

            SelectEntity(newEntity);
        }
    }

    void Editor::Delete()
    {
        if (m_ModeManager.GetMode().Delete())
        {
            return;
        }

        if (m_SelectedAsset)
        {
            DeleteAsset(m_SelectedAsset);
            m_SelectedAsset = nullptr;
        }

        if (!m_SelectedEntities.empty())
        {
            DeleteEntities(m_SelectedEntities);
            m_SelectedEntities.clear();
        }
    }

    void Editor::DeleteEntities(const std::vector<ecs::Id>& entities)
    {
        struct DeletedEntity
        {
            size_t first = 0;
            size_t count = 0;
            ecs::Id scene = {};
            ecs::Prefab prefab = {};
            bool isPrefab = false;
            bool destroyed = false;
            bool isChild = false;
            size_t parent = 0;
            size_t childIndex = 0;
            ui::OutlinePlacement placement = {};
        };

        struct Deletion
        {
            std::vector<DeletedEntity> entries;
            TransactionEntities placed;
        };

        auto* world = Application::Get()->GetWorld();
        std::vector<ecs::Id> roots;
        for (const auto& entity : entities)
        {
            ecs::Id parent = world->GetParent(entity);
            while (parent != ecs::InvalidEntity && !std::ranges::contains(entities, parent))
            {
                parent = world->GetParent(parent);
            }

            if (parent == ecs::InvalidEntity)
            {
                roots.push_back(entity);
            }
        }
        m_OutlineWindow->SortByOutline(roots);

        const auto deletion = std::make_shared<Deletion>();
        TransactionEntities deletedEntities;
        TransactionEntities parents;
        for (const auto& entity : roots)
        {
            std::shared_ptr<asset::binary::Database> prefabDb = world->CreatePrefabDatabaseFromEntity(entity);
            ecs::Prefab prefab = world->CreatePrefabFromDatabase(prefabDb);
            const bool isPrefab = bits::GetFlag(*entity.flags, ecs::IdFlags::PrefabEntity) &&
                                  world->HasComponent<ecs::components::RootComponent>(entity);
            if (isPrefab)
            {
                const auto& asset = world->GetPrefabForEntity(entity).GetAsset();
                prefab.m_Path = asset->m_Path;
                prefab.m_SourcePath = asset->m_SourcePath;
            }
            const auto tree = world->GetEntityTree(entity);
            deletion->entries.push_back({ .first = deletedEntities.size(), .count = tree.size(), .scene = *entity.scene, .prefab = std::move(prefab), .isPrefab = isPrefab });
            deletedEntities.insert(deletedEntities.end(), tree.begin(), tree.end());

            if (const ecs::Id parent = world->GetParent(entity); parent != ecs::InvalidEntity)
            {
                const auto siblings = world->GetChildren(parent);
                auto& entry = deletion->entries.back();
                entry.isChild = true;
                entry.parent = parents.size();
                entry.childIndex = std::ranges::find(siblings, entity) - siblings.begin();
                parents.push_back(parent);
            }
        }
        for (auto& entry : deletion->entries)
        {
            entry.parent += deletedEntities.size();
        }
        deletedEntities.insert(deletedEntities.end(), parents.begin(), parents.end());
        const size_t fixedSize = deletedEntities.size();

        Transactions::Get()->PushEntityAction(std::move(deletedEntities),
            [this, deletion, fixedSize](TransactionEntities& entities)
            {
                auto* world = Application::Get()->GetWorld();
                std::vector<ecs::Id> roots;
                for (auto& entry : deletion->entries)
                {
                    entry.destroyed = world->IsAlive(entities[entry.first]);
                    if (entry.destroyed)
                    {
                        roots.push_back(entities[entry.first]);
                    }
                }

                const auto placements = m_OutlineWindow->CapturePlacements(roots);
                std::vector<uint64_t> numbers;
                size_t next = 0;
                for (auto& entry : deletion->entries)
                {
                    if (!entry.destroyed)
                    {
                        continue;
                    }
                    entry.placement = placements[next++];
                    ui::util::CollectOutlineEntities(entry.placement.item, numbers);
                    for (const uint64_t number : { entry.placement.container, entry.placement.before })
                    {
                        ui::util::CollectOutlineEntities({ .id = number }, numbers);
                    }
                    world->DestroyEntity(entities[entry.first]);
                }

                deletion->placed.assign(numbers.begin(), numbers.end());
                entities.resize(fixedSize);
                entities.insert(entities.end(), deletion->placed.begin(), deletion->placed.end());
            },
            [this, deletion, fixedSize](TransactionEntities& entities)
            {
                auto* world = Application::Get()->GetWorld();
                TransactionEntities from;
                TransactionEntities to;
                for (const auto& entry : deletion->entries)
                {
                    if (!entry.destroyed)
                    {
                        continue;
                    }
                    const ecs::Id root = world->InstantiatePrefab(entry.scene, entry.prefab, nullptr, nullptr, nullptr, !entry.isChild && !entry.isPrefab).GetEntity();
                    if (entry.isChild && world->IsAlive(entities[entry.parent]))
                    {
                        const size_t siblingCount = world->GetChildren(entities[entry.parent]).size();
                        world->InsertChild(entities[entry.parent], root, std::min(entry.childIndex, siblingCount));
                    }
                    const auto tree = world->GetEntityTree(root);
                    for (size_t i = 0; i < tree.size() && i < entry.count; ++i)
                    {
                        from.push_back(entities[entry.first + i]);
                        to.push_back(tree[i]);
                        if (m_EntityToCopy == entities[entry.first + i])
                        {
                            m_EntityToCopy = tree[i];
                        }
                    }
                }
                Transactions::Get()->Remap(from, to);

                const auto numbers = ui::util::BuildRenumbering(deletion->placed, std::span(entities).subspan(fixedSize));
                for (const auto& entry : deletion->entries)
                {
                    if (!entry.destroyed)
                    {
                        continue;
                    }
                    ui::OutlinePlacement placement = entry.placement;
                    ui::util::RenumberOutline(placement.item, numbers);
                    for (uint64_t* number : { &placement.container, &placement.before })
                    {
                        if (const auto it = numbers.find(*number); it != numbers.end())
                        {
                            *number = it->second;
                        }
                    }
                    m_OutlineWindow->RestorePlacement(entities[entry.first], placement);
                }
            });
    }

    bool Editor::HasValidCopySelection() const
    {
        return GetSelectedEntity() != ecs::InvalidEntity ||
                m_SelectedAsset;
    }

    bool Editor::HasValidPasteTarget() const
    {
        return m_EntityToCopy != ecs::InvalidEntity || !m_CutEntity.m_Entities.empty();
    }

    void Editor::OnViewportSizeChanged(int x, int y)
    {
        m_FrameBuffer = render::Renderer::Get<render::Renderer>()->CreateFrameBuffer(asset::texture::Format::BGRA8, asset::texture::Format::Depth32, { x, y });

        m_AssetFrameBuffer = render::Renderer::Get<render::Renderer>()->CreateFrameBuffer(asset::texture::Format::BGRA8, asset::texture::Format::Depth32, { x, y });
    }

    void Editor::ToggleGameMode()
    {
        auto world = Application::Get()->GetWorld();
        m_GameMode = !m_GameMode;

        if (!m_GameMode)
        {
            StopMultiplayer();
            Application::Get()->StopNetworkSession();
            for (const auto& scene : world->GetScenes())
            {
                if (std::ranges::find(m_ScenesBeforePlay, scene) == m_ScenesBeforePlay.end())
                {
                    world->DestroyScene(scene);
                }
            }
            m_LoadedScene = world->ReloadSceneFromTemp(m_LoadedScene);
            world->UnloadDefaultScene();
            CreateEditorPlane();
        }
        else
        {
            if (m_Plane != ecs::InvalidEntity)
            {
                Application::Get()->GetWorld()->DestroyEntity(m_Plane);
                m_Plane = ecs::InvalidEntity;
            }

            m_OutlineWindow->StoreSceneLayout();
            world->SaveSceneToTemp(m_LoadedScene);
            m_ScenesBeforePlay = world->GetScenes();
            if (Application::HasNetworking() && m_PlayerCount > 1)
            {
                StartMultiplayer();
            }
        }
    }

    void Editor::StartMultiplayer()
    {
        auto* app = Application::Get();
        if (!app->StartNetworkSession(net::NetworkRole::Server, "127.0.0.1", 27015))
        {
            debug::Log::Error("Editor: could not host, playing with one player");
            return;
        }
        m_Multiplayer = true;

        const auto map = std::format("/tmp/editor_scene_{}", m_ScenePath.substr(m_ScenePath.find_last_of('/') + 1));
        std::vector<std::string> arguments = { "-noeditor", "-client", "-map", map };
        for (const auto* name : { "-port", "-latency", "-jitter" })
        {
            if (const auto value = app->GetArgumentValue(name); !value.empty())
            {
                arguments.insert(arguments.end(), { name, value });
            }
        }
        if (app->HasArgument("-netstats"))
        {
            arguments.emplace_back("-netstats");
        }
        const auto& windowSize = project::MultiplayerSettings::Get().multiplayerClientWindowSize;
        arguments.insert(arguments.end(), { "-width", std::to_string(std::max(windowSize.x, 320)),
                                            "-height", std::to_string(std::max(windowSize.y, 180)) });
        for (int player = 1; player < m_PlayerCount; ++player)
        {
            const int64_t client = Process::LaunchSelf(arguments);
            if (client == Process::Invalid)
            {
                debug::Log::Error("Editor: could not launch a client");
                continue;
            }
            m_ClientProcesses.push_back(client);
        }
    }

    void Editor::StopMultiplayer()
    {
        if (!m_Multiplayer)
        {
            return;
        }

        m_Multiplayer = false;
        for (const int64_t client : m_ClientProcesses)
        {
            Process::Terminate(client);
        }
        m_ClientProcesses.clear();
        Application::Get()->StopNetworkSession();
    }

    void Editor::SaveAll()
    {
        if (!m_GameMode)
        {
            m_ModeManager.GetMode().Save();
            for (const auto& [id, window] : m_PinnedPropertiesWindows)
            {
                if (const auto* asset = std::get_if<std::shared_ptr<asset::Asset>>(&window->GetTarget()))
                {
                    SaveAsset(*asset);
                }
            }
        }
    }

    void Editor::SaveLoadedScene()
    {
        if (m_LoadedScene != ecs::InvalidEntity)
        {
            m_OutlineWindow->StoreSceneLayout();
            SaveScene();
        }
    }

    float Editor::CreateMainMenuBar(const float top)
    {
        auto menuBar = ui::util::CreateMenuBar(m_EditorScene, top);
        ui::util::MenuOptions appOptions = {
            { "Project Settings", [this] { OpenProjectSettings(); } }
        };
        const auto architectures = GetPackageArchitectures();
        if (architectures.empty())
        {
            appOptions.emplace_back("Package", [this] { Package({}); });
        }
        for (const auto architecture : architectures)
        {
            appOptions.emplace_back(std::format("Package ({})", architecture), [this, architecture] { Package(architecture); });
        }
        ui::util::AddFileMenu(menuBar, {
            { "Save", [this] { SaveAll(); } }
        }, appOptions);
        ui::util::AddMenu(menuBar, "Tools", {
            { "Profiler", [this] { OpenProfiler(); } }
        });
        return menuBar.height;
    }

    void Editor::Package(const std::string_view architecture)
    {
        if (!m_Packaging.valid())
        {
            m_PackageLog = "Packaging started\n";
            ClosePackageLog();
            m_Packaging = std::async(std::launch::async, [this, architecture]
            {
                return util::PackageGame(architecture, [this](const std::string_view output)
                {
                    std::lock_guard lock(m_PackageOutputMutex);
                    m_PendingPackageOutput += output;
                });
            });
        }

        if (!m_PackageLogWindow)
        {
            m_PackageLogWindow = new ui::PackageLogWindow(this);
            m_PackageLogWindow->ConstructUI();
        }
    }

    void Editor::ClosePackageLog()
    {
        if (m_PackageLogWindow)
        {
            m_PackageLogWindow->DestroyUI();
            delete m_PackageLogWindow;
            m_PackageLogWindow = nullptr;
        }
    }

    void Editor::UpdatePackaging()
    {
        const bool finished = m_Packaging.valid() && m_Packaging.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
        {
            std::lock_guard lock(m_PackageOutputMutex);
            m_PackageLog += m_PendingPackageOutput;
            m_PendingPackageOutput.clear();
        }

        if (finished)
        {
            if (const std::string error = m_Packaging.get(); error.empty())
            {
                m_PackageLog += std::format("\nPackaged to {}/save/package\n", APP_DIR);
                debug::Log::Info("Editor: packaged to {}/save/package", APP_DIR);
                Process::OpenFolder(std::format("{}/save/package", APP_DIR));
            }
            else
            {
                m_PackageLog += std::format("\nPackaging failed: {}\n", error);
                debug::Log::Error("Editor: packaging failed: {}", error);
            }
        }

        if (m_PackageLogWindow)
        {
            m_PackageLogWindow->Update();
        }
    }

    void Editor::OpenProjectSettings()
    {
        if (!m_ProjectSettingsWindow)
        {
            m_ProjectSettingsWindow = new ui::ProjectSettingsWindow(this);
            m_ProjectSettingsWindow->ConstructUI();
        }
    }

    void Editor::CloseProjectSettings()
    {
        if (m_ProjectSettingsWindow)
        {
            m_ProjectSettingsWindow->DestroyUI();
            delete m_ProjectSettingsWindow;
            m_ProjectSettingsWindow = nullptr;
        }
    }

    void Editor::OpenProfiler()
    {
        if (!m_ProfilerWindow)
        {
            m_ProfilerWindow = new ui::profiler::ProfilerWindow(this);
            m_ProfilerWindow->ConstructUI();
        }
    }

    void Editor::CloseProfiler()
    {
        if (m_ProfilerWindow)
        {
            m_ProfilerWindow->DestroyUI();
            delete m_ProfilerWindow;
            m_ProfilerWindow = nullptr;
        }
    }

    std::string Editor::DuplicateAsset(const std::shared_ptr<asset::Asset>& asset)
    {
        auto type = asset->GetReflectType();
        auto& vfs = io::VFS::Get();
        auto metaManager = asset::meta::MetaManager::Get();

        auto db = asset::binary::Database::Create(false);
        db->SetRootStruct(db->GetOrCreateStruct(type->GetTypeName(nullptr), type->GetStructLayout(nullptr)));
        auto root = db->GetRoot();
        type->Serialize(asset.get(), root, {});

        auto sourcePathExtensionIt = asset->m_SourcePath.find(".");
        std::string newSourcePath = asset->m_SourcePath;
        newSourcePath.replace(sourcePathExtensionIt, 1, "_1.");
        root.Set("m_SourcePath", newSourcePath);

        auto metaPath = metaManager->GetMetaPath(asset->m_Path);

        int index = 1;
        while (vfs.Exists(newSourcePath))
        {
            index++;
            newSourcePath.replace(sourcePathExtensionIt, 2, std::format("_{}", index));
        }

        if (asset->UsesMetaData())
        {
            auto newMetaPath = metaManager->GetMetaPath(newSourcePath);
            vfs.Copy(metaPath, newMetaPath);
        }

        std::string newPath = asset::util::GetAssetBuiltPath(newSourcePath);
        db->Save(newPath);
        vfs.Copy(asset->m_SourcePath, newSourcePath);

        return newPath;
    }

    void Editor::SaveAsset(const std::shared_ptr<asset::Asset>& asset)
    {
        auto metaManager = asset::meta::MetaManager::Get();
        if (asset->UsesMetaData())
        {
            auto metaPath = metaManager->GetMetaPath(asset->m_Path);
            auto meta = metaManager->GetOrCreateMetaDataForAsset(asset.get());

            auto type = meta->GetReflectType();
            auto db = asset::binary::Database::Create(false);
            db->SetRootStruct(db->GetOrCreateStruct(type->GetTypeName(nullptr), type->GetStructLayout(nullptr)));
            auto root = db->GetRoot();
            type->Serialize(meta.get(), root, {});

            io::VFS::Get().WriteText(metaPath, db->ToJson().dump(4));

            auto* bp = asset::builder::AssetBuilder::GetBlueprintForAsset(asset->m_SourcePath);
            for (const auto& builtAsset : bp->BuildAsset(asset->m_SourcePath, asset->m_Path))
            {
                if (!builtAsset.fileNameSuffix.empty())
                {
                    auto outputPath = asset->m_Path;
                    auto extensionIt = outputPath.find_last_of(".");
                    outputPath.insert(extensionIt, builtAsset.fileNameSuffix);
                    builtAsset.db->Save(outputPath);
                }
                else
                {
                    builtAsset.db->Save(asset->m_Path);
                }
            }
            asset::AssetManager::Get()->ForceReloadAsset(asset->m_Path, asset->GetReflectType());
        }
        else
        {
            auto type = asset->GetReflectType();
            auto db = asset::binary::Database::Create(false);
            db->SetRootStruct(db->GetOrCreateStruct(type->GetTypeName(nullptr), type->GetStructLayout(nullptr)));
            auto root = db->GetRoot();
            type->Serialize(asset.get(), root, {});

            db->Save(asset->m_Path);
            io::VFS::Get().WriteText(asset->m_SourcePath, db->ToJson().dump(4));
            asset::AssetManager::Get()->ForceReloadAsset(asset->m_Path, asset->GetReflectType());
        }
        Application::Get()->GetEditor()->GetThumbnailCache().Invalidate(asset->m_Path);
    }

    void Editor::DeleteAsset(const std::shared_ptr<asset::Asset>& asset)
    {
        const auto editingAsset = m_ModeManager.GetMode().GetEditingAsset();
        if (editingAsset && editingAsset->m_Path == asset->m_Path)
        {
            m_ModeManager.ExitAssetMode();
        }

        auto& vfs = io::VFS::Get();
        if (asset->UsesMetaData())
        {
            auto metaManager = asset::meta::MetaManager::Get();
            auto metaPath = metaManager->GetMetaPath(asset->m_Path);
            vfs.Delete(metaPath);
        }
        vfs.Delete(asset->m_Path);
        vfs.Delete(asset->m_SourcePath);

        if (GetSelectedAsset() == asset)
        {
            DeSelectAll();
        }

        asset::AssetManager::Get()->ReleaseAsset(asset->m_Path);
    }

    void Editor::RestoreAsset(const std::shared_ptr<asset::Asset>& asset, const std::shared_ptr<asset::meta::MetaData>& meta)
    {
        if (asset->UsesMetaData())
        {
            const auto metaManager = asset::meta::MetaManager::Get();
            const auto metaPath = metaManager->GetMetaPath(asset->m_Path);
            metaManager->SaveMetaData(meta);
        }
        SaveAsset(asset);
    }

    void Editor::RenameAsset(const std::shared_ptr<asset::Asset>& asset,
                             const std::string& newPath)
    {
        auto metaManager = asset::meta::MetaManager::Get();
        auto& vfs = io::VFS::Get();

        std::string oldPath = asset->m_Path;
        std::string metaPath = metaManager->GetMetaPath(asset->m_Path);
        std::string oldSourcePath = asset->m_SourcePath;
        std::string newSourcePath = asset::util::GetSourcePath(newPath, asset->GetSourceFileExtension());

        asset->m_Path = newPath;
        asset->m_SourcePath = newSourcePath;
        auto type = asset->GetReflectType();
        auto db = asset::binary::Database::Create(false);
        db->SetRootStruct(db->GetOrCreateStruct(type->GetTypeName(nullptr), type->GetStructLayout(nullptr)));
        auto root = db->GetRoot();
        type->Serialize(asset.get(), root, {});
        db->Save(asset->m_Path);
        vfs.Delete(oldPath);
        asset::AssetManager::Get()->ReleaseAsset(oldPath);

        vfs.Rename(oldSourcePath, newSourcePath);

        if (asset->UsesMetaData())
        {
            std::string newMetaPath = metaManager->GetMetaPath(asset->m_Path);
            vfs.Rename(metaPath, newMetaPath);
        }

        if (m_ScenePath == oldPath)
        {
            m_ScenePath = newPath;
        }
    }

    void Editor::DeSelectAll()
    {
        if (m_SelectedEntities.empty() && !m_SelectedSingletonComp && m_ModeManager.IsEditingAsset() &&
            (!m_SelectedAsset || m_ModeManager.GetMode().IsPreviewedAsset(m_SelectedAsset)))
        {
            m_ModeManager.ExitAssetMode();
            return;
        }

        ClearSelection();
    }

    void Editor::ClearSelection()
    {
        m_SelectedEntities.clear();
        m_SelectedSingletonComp = nullptr;
        m_SelectedAsset = nullptr;
    }

    void Editor::SaveScene()
    {
        if (SPARK_VERIFY(m_LoadedScene))
        {
            auto world = Application::Get()->GetWorld();
            world->SaveScene(m_LoadedScene, m_ScenePath, m_EditorCameraPos, m_EditorCameraRot, true);
            world->SaveScene(m_LoadedScene, asset::util::GetSourcePath(m_ScenePath, ".json"), m_EditorCameraPos, m_EditorCameraRot, false);
            m_ThumbnailCache.Invalidate(m_ScenePath);
        }
    }

    void Editor::CreateEditorPlane()
    {
        auto world = Application::Get()->GetWorld();

        m_Plane = world->CreateEntity(GetEditorScene(), "Editor Plane");
        auto planeTransform = world->AddComponent<ecs::components::TransformComponent>(m_Plane);
        planeTransform->rot.x = -90;
        planeTransform->scale = 100;
        auto planeModel = world->AddComponent<ecs::components::MeshComponent>(m_Plane);
        planeModel->model = "/engine_assets/models/plane.sass";
        planeModel->materialAsset = "/engine_assets/materials/editor_plane.sass";
    }

    void Editor::SetPlayerCount(const int count)
    {
        m_PlayerCount = std::clamp(count, 1, MaxPlayers);
        SavePrefs();
    }

    void Editor::LoadPrefs()
    {
        if (!io::VFS::Get().Exists("/save/editor_prefs.json"))
        {
            return;
        }

        nlohmann::json json = nlohmann::json::parse(io::VFS::Get().ReadText("/save/editor_prefs.json"));
        m_SplitViewSlider0 = json["slider0"];
        m_SplitViewSlider1 = json["slider1"];
        m_SplitViewSlider2 = json["slider2"];
        m_PlayerCount = std::clamp(json.value("players", 1), 1, MaxPlayers);
        io::VFS::Get().WriteText("/save/editor_prefs.json", json.dump(4));
    }

    void Editor::SavePrefs()
    {
        nlohmann::json json;
        json["slider0"] = m_SplitViewSlider0;
        json["slider1"] = m_SplitViewSlider1;
        json["slider2"] = m_SplitViewSlider2;
        json["players"] = m_PlayerCount;
        io::VFS::Get().WriteText("/save/editor_prefs.json", json.dump(4));
    }

    const std::shared_ptr<asset::Asset>& Editor::GetSelectedAsset() const
    {
        return m_SelectedAsset;
    }

    void Editor::SelectAsset(const std::shared_ptr<asset::Asset>& asset, bool force)
    {
        m_SelectedEntities.clear();
        m_SelectedSingletonComp = nullptr;
        m_SelectedAsset = asset;
        m_ForceSelection = force;
    }
}
