#include "ViewportWindow.h"
#include "engine/render/Renderer.h"

#include "editor/singleton_components/DragDropStateComponent.h"
#include "editor/ui/util/ExitModeButtonUtil.h"
#include "editor/util/ViewportUtil.h"
#include "engine/Application.h"
#include "engine/asset/AssetManager.h"
#include "engine/asset/mesh/Model.h"
#include "engine/asset/mesh/StaticMesh.h"
#include "engine/animation/util/AnimatorUtil.h"
#include "engine/camera/ActiveCameraComponent.h"
#include "engine/ecs/components/AnimatorComponent.h"
#include "engine/ecs/components/SkinnedMeshComponent.h"
#include "engine/ecs/components/MeshComponent.h"
#include "engine/ecs/components/TransformComponent.h"
#include "engine/geo/util/CollisionUtil.h"
#include "engine/input/InputUtil.h"
#include "engine/particles/components/ParticleSystemComponent.h"
#include "engine/render/FrameBuffer.h"
#include "engine/render/MaterialInstance.h"
#include "engine/render/render_fwd.h"
#include "engine/string/util/StringUtil.h"
#include "engine/ui/components/ButtonComponent.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/TextComponent.h"
#include "engine/ui/components/TitleBarComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/components/WindowComponent.h"
#include "engine/ui/util/WindowUtil.h"

namespace se::editor::ui
{
    void ViewportWindow::Update()
    {
        ToolWindow::Update();
        if (!m_Valid)
        {
            return;
        }

        UpdateModeVisibility();

        auto app = Application::Get();
        auto editor = app->GetEditor();
        auto world = app->GetWorld();
        se::ui::components::RectTransformComponent* viewportRect = world->GetComponent<se::ui::components::RectTransformComponent>(m_Viewport);

        // awaiting layout.
        if (viewportRect->rect.size.x <= 0 || viewportRect->rect.size.y <= 0)
        {
            return;
        }

        const bool editingAsset = editor->GetModeManager().IsEditingAsset();
        if (viewportRect->rect != m_ViewportRect || editingAsset != m_LastEditingAsset)
        {
            m_LastEditingAsset = editingAsset;
            m_OnViewportSizeChanged(viewportRect->rect.size.x, viewportRect->rect.size.y);
            auto imageComp = world->GetComponent<se::ui::components::ImageComponent>(m_Viewport);
            const auto viewportTexture = render::Renderer::Get<render::Renderer>()->GetFrameBufferColorTexture(editor->GetActiveFrameBuffer());
            imageComp->materialInstance->SetUniform("Texture", 1, &viewportTexture);
        }
        m_ViewportRect = viewportRect->rect;

        if (m_PlayPressed)
        {
            editor->GetModeManager().GetMode().OnPlayPressed();
            UpdatePlayButtonTexture();
            UpdatePauseButtonTexture();
            m_PlayPressed = false;
        }

        if (m_MultiplayerPressed)
        {
            editor->StartMultiplayer();
            UpdatePlayButtonTexture();
            UpdatePauseButtonTexture();
            m_MultiplayerPressed = false;
        }

        if (const bool paused = editor->GetModeManager().GetMode().IsPaused(); paused != m_LastPaused)
        {
            m_LastPaused = paused;
            UpdatePauseButtonTexture();
        }

        HandleDragDrop();
    }

    void ViewportWindow::ConstructUI()
    {
        auto app = Application::Get();
        auto world = app->GetWorld();
        auto editor = app->GetEditor();

        se::ui::components::RectTransformComponent *windowTransform;
        se::ui::components::WindowComponent *windowComp;
        se::ui::components::TitleBarComponent *titleBarComp;
        ecs::Id contentArea;
        ecs::Id titleArea;
        m_Window = ::se::ui::util::CreateWindow(&windowTransform,
                                                &windowComp,
                                                &titleBarComp,
                                                contentArea,
                                                titleArea,
                                                "Viewport",
                                                editor->GetEditorScene());
        windowTransform->anchors = {0.f, 0.f, 0.f, 0.f};
        windowTransform->minX = 310;
        windowTransform->maxX = 850;
        windowTransform->minY = 20;
        windowTransform->maxY = 380;

        m_Viewport = world->CreateEntity(editor->GetEditorScene(), "Viewport Image");
        auto imageTransform = world->AddComponent<se::ui::components::RectTransformComponent>(m_Viewport);
        imageTransform->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        world->AddComponent<se::ui::components::WidgetComponent>(m_Viewport);
        auto imageComp = world->AddComponent<se::ui::components::ImageComponent>(m_Viewport);
        static std::shared_ptr<render::Material> material = nullptr;
        if (!material)
        {
            material = std::make_shared<render::Material>(
                std::vector{ asset::AssetReference<asset::Shader>("/engine_assets/shaders/ui.sass") },
                std::vector{ asset::AssetReference<asset::Shader>("/engine_assets/shaders/framebuffer_texture.sass") });
#if OPENGL_RENDERER
            material->GetShaderSettings().SetSetting("ymod", -1.f, true);
#else
            material->GetShaderSettings().SetSetting("ymod", 1.f, true);
#endif
        }

        imageComp->materialInstance = std::make_shared<render::MaterialInstance>(material);
        const auto viewportTexture = render::Renderer::Get<render::Renderer>()->GetFrameBufferColorTexture(app->GetEditor()->GetFrameBuffer());
        imageComp->materialInstance->SetUniform("Texture", 1, &viewportTexture);
        world->AddChild(contentArea, m_Viewport);
        m_Valid = true;

        auto playPauseBg = world->CreateEntity(editor->GetEditorScene(), "BG");
        auto playPauseBgRect = world->AddComponent<se::ui::components::RectTransformComponent>(playPauseBg);
        playPauseBgRect->anchors = { .left = 0.5f, .right = 0.5f, .top = 0.f, .bottom = 0.f };
        playPauseBgRect->minX = -52;
        playPauseBgRect->maxX = 52;
        playPauseBgRect->minY = 4;
        playPauseBgRect->maxY = 28;
        world->AddComponent<se::ui::components::WidgetComponent>(playPauseBg);
        auto playPauseBgImage = world->AddComponent<se::ui::components::ImageComponent>(playPauseBg);
        auto bgMaterial = asset::AssetManager::Get()->GetAsset<render::Material>("/engine_assets/materials/ui_alpha_texture.sass");
        playPauseBgImage->materialInstance = std::make_shared<render::MaterialInstance>(bgMaterial);
        asset::AssetReference<asset::Texture> bgImage = "/engine_assets/textures/editor_play_pause_bg.sass";
        playPauseBgImage->materialInstance->SetUniform("Texture", 1, &bgImage);
        world->AddChild(titleArea, playPauseBg);
        m_PlayPauseBg = playPauseBg;

        m_PlayButton = world->CreateEntity(editor->GetEditorScene(), "Editor Play Button");
        auto playButtonRect = world->AddComponent<se::ui::components::RectTransformComponent>(m_PlayButton);
        playButtonRect->anchors = { .left = 0.5f, .right = 0.5f, .top = 0.f, .bottom = 0.f };
        playButtonRect->minX = -35;
        playButtonRect->maxX = -15;
        playButtonRect->minY = 2;
        playButtonRect->maxY = 22;
        auto playButton = world->AddComponent<se::ui::components::ButtonComponent>(m_PlayButton);
        playButton->image = "/engine_assets/textures/editor_play.sass";
        playButton->pressedImage = "/engine_assets/textures/editor_play_pressed.sass";
        playButton->hoveredImage = "/engine_assets/textures/editor_play_hovered.sass";
        playButton->onReleased.Subscribe([this](input::MouseButton, bool)
        {
            m_PlayPressed = true;
        });
        world->AddChild(playPauseBg, m_PlayButton);

        m_MultiplayerButton = world->CreateEntity(editor->GetEditorScene(), "Editor Multiplayer Button");
        auto multiplayerButtonRect = world->AddComponent<se::ui::components::RectTransformComponent>(m_MultiplayerButton);
        multiplayerButtonRect->anchors = { .left = 0.5f, .right = 0.5f, .top = 0.f, .bottom = 0.f };
        multiplayerButtonRect->minX = -10;
        multiplayerButtonRect->maxX = 10;
        multiplayerButtonRect->minY = 2;
        multiplayerButtonRect->maxY = 22;
        world->AddComponent<se::ui::components::WidgetComponent>(m_MultiplayerButton);
        auto multiplayerButton = world->AddComponent<se::ui::components::ButtonComponent>(m_MultiplayerButton);
        multiplayerButton->image = "/engine_assets/textures/editor_play_multiplayer.sass";
        multiplayerButton->pressedImage = "/engine_assets/textures/editor_play_multiplayer_pressed.sass";
        multiplayerButton->hoveredImage = "/engine_assets/textures/editor_play_multiplayer_hovered.sass";
        multiplayerButton->onReleased.Subscribe([this](input::MouseButton, bool)
        {
            m_MultiplayerPressed = true;
        });
        world->AddChild(playPauseBg, m_MultiplayerButton);

        m_PauseButton = world->CreateEntity(editor->GetEditorScene(), "Editor Play Button");
        auto pauseButtonRect = world->AddComponent<se::ui::components::RectTransformComponent>(m_PauseButton);
        pauseButtonRect->anchors = { .left = 0.5f, .right = 0.5f, .top = 0.f, .bottom = 0.f };
        pauseButtonRect->minX = 15;
        pauseButtonRect->maxX = 35;
        pauseButtonRect->minY = 2;
        pauseButtonRect->maxY = 22;
        auto pauseButton = world->AddComponent<se::ui::components::ButtonComponent>(m_PauseButton);
        pauseButton->image = "/engine_assets/textures/editor_pause.sass";
        pauseButton->pressedImage = "/engine_assets/textures/editor_pause_pressed.sass";
        pauseButton->hoveredImage = "/engine_assets/textures/editor_pause_hovered.sass";
        pauseButton->onReleased.Subscribe([](input::MouseButton, bool)
        {
            Application::Get()->GetEditor()->GetModeManager().GetMode().OnPausePressed();
        });
        world->AddChild(playPauseBg, m_PauseButton);

        m_ExitButton = util::CreateExitModeButton(editor->GetEditorScene(), titleArea, "Viewport");
        UpdateModeVisibility();

        ecs::Id titleBarTextEntity = world->CreateEntity(editor->GetEditorScene(), "TitleBarText");
        auto titleBarText = world->AddComponent<se::ui::components::TextComponent>(titleBarTextEntity);
        titleBarText->font = "/engine_assets/fonts/CascadiaCode.sass";
        titleBarText->fontSize = 14;
        titleBarText->text = "Show UI";
        auto titleBarTextTransform = world->AddComponent<se::ui::components::RectTransformComponent>(titleBarTextEntity);
        titleBarTextTransform->minX = 82;
        titleBarTextTransform->minY = 8;
        titleBarTextTransform->maxY = 26;
        titleBarTextTransform->anchors = { 1.f, 1.f, 0.f, 0.f };
        world->AddComponent<se::ui::components::WidgetComponent>(titleBarTextEntity);
        world->AddChild(titleArea, titleBarTextEntity);

        m_UIVisibleCheckBox = world->CreateEntity(editor->GetEditorScene(), "Border");
        auto button = world->AddComponent<se::ui::components::ButtonComponent>(m_UIVisibleCheckBox);
        static asset::AssetReference<asset::Texture> checkedTexture = "/engine_assets/textures/checkbox_checked.sass";
        static asset::AssetReference<asset::Texture> unCheckedTexture = "/engine_assets/textures/checkbox_unchecked.sass";
        button->image = m_UIVisible ? checkedTexture : unCheckedTexture;
        button->pressedImage = m_UIVisible ? checkedTexture : unCheckedTexture;
        button->hoveredImage = m_UIVisible ? checkedTexture : unCheckedTexture;
        button->onReleased.Subscribe([this, world](input::MouseButton, bool)
        {
            m_UIVisible = !m_UIVisible;
            world->SetUIVisibility(m_UIVisible);

            auto button = world->GetComponent<se::ui::components::ButtonComponent>(m_UIVisibleCheckBox);
            button->image = m_UIVisible ? checkedTexture : unCheckedTexture;
            button->pressedImage = m_UIVisible ? checkedTexture : unCheckedTexture;
            button->hoveredImage = m_UIVisible ? checkedTexture : unCheckedTexture;
        });
        auto innerTransform = world->AddComponent<se::ui::components::RectTransformComponent>(m_UIVisibleCheckBox);
        innerTransform->anchors = { .left = 1.f, .right = 1.f, .top = 0.f, .bottom = 0.f };
        innerTransform->minY = 6;
        innerTransform->minX = 24;
        innerTransform->maxY = 24;
        innerTransform->maxX = 6;
        world->AddChild(titleArea, m_UIVisibleCheckBox);
        m_ToolbarEntities = { titleBarTextEntity, m_UIVisibleCheckBox };
    }

    void ViewportWindow::SetToolbarVisible(const bool visible)
    {
        auto world = Application::Get()->GetWorld();
        for (const auto& entity : m_ToolbarEntities)
        {
            auto* widget = world->GetComponent<se::ui::components::WidgetComponent>(entity);
            if (!widget)
            {
                widget = world->AddComponent<se::ui::components::WidgetComponent>(entity);
            }
            widget->visibility = visible
                ? se::ui::Visibility::Visible
                : se::ui::Visibility::Collapsed;
            widget->dirty = true;
        }
    }

    void ViewportWindow::UpdateModeVisibility() const
    {
        auto* world = Application::Get()->GetWorld();
        auto* editor = Application::Get()->GetEditor();
        const bool editingAsset = editor->GetModeManager().IsEditingAsset();
        const std::pair<ecs::Id, bool> visibilities[] =
        {
            { m_PlayPauseBg, !editingAsset },
            { m_ExitButton, editingAsset && !editor->HasViewportDocument() },
            { m_MultiplayerButton, Application::HasNetworking() && !editor->InGameMode() },
        };

        for (const auto& [entity, visible] : visibilities)
        {
            auto* widget = world->GetComponent<se::ui::components::WidgetComponent>(entity);
            const auto visibility = visible ? se::ui::Visibility::Visible : se::ui::Visibility::Collapsed;
            if (widget->visibility != visibility)
            {
                widget->visibility = visibility;
                widget->dirty = true;
            }
        }
    }

    void ViewportWindow::DestroyUI()
    {
        m_Valid = false;
    }

    void ViewportWindow::HandleDragDrop()
    {
        auto* app = Application::Get();
        auto* world = app->GetWorld();
        auto* editor = app->GetEditor();

        auto* viewportRect = world->GetComponent<se::ui::components::RectTransformComponent>(m_Viewport);

        auto* dragDropState = world->GetSingletonComponent<singleton_components::DragDropStateComponent>();
        if (!dragDropState->dragDropAsset ||
            (editor->GetModeManager().IsEditingAsset() && !editor->GetModeManager().IsEditingPrefab()))
        {
            return;
        }

        auto* inputComp = world->GetSingletonComponent<input::InputComponent>();
        if (viewportRect->rect.Contains(math::IntVec2(inputComp->mouseX, inputComp->mouseY)))
        {
            if (!input::InputUtil::IsMouseButtonDown(inputComp, input::MouseButton::Left))
            {
                ecs::Id entity = ecs::InvalidEntity;
                if (dragDropState->dragDropAsset->GetReflectType() == reflect::TypeResolver<ecs::Prefab>::Get())
                {
                    entity = world->InstantiatePrefab(editor->GetLoadedScene(), std::static_pointer_cast<ecs::Prefab>(dragDropState->dragDropAsset)).GetEntity();
                }
                else if (dragDropState->dragDropAsset->GetReflectType() == reflect::TypeResolver<particles::ParticleSystem>::Get())
                {
                    entity = world->CreateEntity(editor->GetLoadedScene(), dragDropState->dragDropAsset->GetName());
                    world->AddComponent<particles::components::ParticleSystemComponent>(entity)->system = dragDropState->dragDropAsset->m_Path;
                    world->AddComponent<ecs::components::TransformComponent>(entity);
                }
                else if (dragDropState->dragDropAsset->GetReflectType() == reflect::TypeResolver<asset::Model>::Get())
                {
                    auto modelAsset = std::static_pointer_cast<asset::Model>(dragDropState->dragDropAsset);
                    entity = world->CreateEntity(editor->GetLoadedScene(), dragDropState->dragDropAsset->GetName());
                    auto* mesh = world->AddComponent<ecs::components::MeshComponent>(entity);
                    mesh->model = modelAsset;
                    if (!modelAsset->HasMaterial())
                    {
                        mesh->materialAsset = "/engine_assets/materials/M_DefaultLitNoTexture.sass";
                    }
                    world->AddComponent<ecs::components::TransformComponent>(entity);
                }
                else if (dragDropState->dragDropAsset->GetReflectType() == reflect::TypeResolver<asset::SkinnedModel>::Get())
                {
                    auto modelAsset = std::static_pointer_cast<asset::SkinnedModel>(dragDropState->dragDropAsset);
                    entity = world->CreateEntity(editor->GetLoadedScene(), dragDropState->dragDropAsset->GetName());
                    auto* mesh = world->AddComponent<ecs::components::SkinnedMeshComponent>(entity);
                    mesh->model = modelAsset;
                    if (!modelAsset->HasMaterial())
                    {
                        mesh->materialAsset = "/engine_assets/materials/M_SkinnedLitNoTexture.sass";
                    }
                    auto* animator = world->AddComponent<ecs::components::AnimatorComponent>(entity);
                    if (!modelAsset->GetClips().empty())
                    {
                        se::animation::util::Play(*animator, 0, modelAsset->GetClips().front().name);
                    }
                    world->AddComponent<ecs::components::TransformComponent>(entity);
                }

                if (entity == ecs::InvalidEntity)
                {
                    return;
                }

                auto* transform = world->GetComponent<ecs::components::TransformComponent>(entity);
                if (transform)
                {
                    auto* cameraComp = world->GetSingletonComponent<camera::ActiveCameraComponent>();
                    auto ray = editor::util::GetEditorMouseRay(inputComp, cameraComp);
                    math::Vec3 forward(cos(cameraComp->rot.x) * sin(cameraComp->rot.y),
                                       sin(cameraComp->rot.x),
                                       cos(cameraComp->rot.x) * cos(cameraComp->rot.y));
                    geo::Plane plane =
                    {
                        .normal = { 0.f, 1.f, 0.f },
                        .center = cameraComp->pos + forward * 15.8
                    };
                    auto hit = geo::util::RayCastPlane(ray, plane);
                    if (hit.has_value())
                    {
                        transform->pos = hit.value().intersectionPoint;
                    }
                    else
                    {
                        transform->pos = {};
                    }
                }
            }
        }
    }

    void ViewportWindow::UpdatePlayButtonTexture() const
    {
        auto app = Application::Get();
        auto world = app->GetWorld();
        auto editor = app->GetEditor();
        auto playButton = world->GetComponent<se::ui::components::ButtonComponent>(m_PlayButton);
        if (!editor->InGameMode())
        {
            playButton->image = "/engine_assets/textures/editor_play.sass";
            playButton->pressedImage = "/engine_assets/textures/editor_play_pressed.sass";
            playButton->hoveredImage = "/engine_assets/textures/editor_play_hovered.sass";
        }
        else
        {
            playButton->image = "/engine_assets/textures/editor_stop.sass";
            playButton->pressedImage = "/engine_assets/textures/editor_stop_pressed.sass";
            playButton->hoveredImage = "/engine_assets/textures/editor_stop_hovered.sass";
        }
    }

    void ViewportWindow::UpdatePauseButtonTexture() const
    {
        auto world = Application::Get()->GetWorld();
        if (Application::Get()->GetEditor()->GetModeManager().GetMode().IsPaused())
        {
            auto pauseButton = world->GetComponent<se::ui::components::ButtonComponent>(m_PauseButton);
            pauseButton->image = "/engine_assets/textures/editor_pause_active.sass";
            pauseButton->pressedImage = "/engine_assets/textures/editor_pause_active_pressed.sass";
            pauseButton->hoveredImage = "/engine_assets/textures/editor_pause_active_hovered.sass";
        }
        else
        {
            auto pauseButton = world->GetComponent<se::ui::components::ButtonComponent>(m_PauseButton);
            pauseButton->image = "/engine_assets/textures/editor_pause.sass";
            pauseButton->pressedImage = "/engine_assets/textures/editor_pause_pressed.sass";
            pauseButton->hoveredImage = "/engine_assets/textures/editor_pause_hovered.sass";
        }
    }
}
