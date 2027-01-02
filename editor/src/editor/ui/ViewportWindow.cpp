#include "ViewportWindow.h"
#include "engine/render/Renderer.h"

#include "editor/singleton_components/DragDropStateComponent.h"
#include "editor/ui/Style.h"
#include "editor/ui/profiler/util/ProfilerWidgetUtil.h"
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
        UpdatePlayFrame();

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
        }

        imageComp->materialInstance = std::make_shared<render::MaterialInstance>(material);
        const auto viewportTexture = render::Renderer::Get<render::Renderer>()->GetFrameBufferColorTexture(app->GetEditor()->GetFrameBuffer());
        imageComp->materialInstance->SetUniform("Texture", 1, &viewportTexture);
        world->AddChild(contentArea, m_Viewport);
        m_Valid = true;

        ecs::Id titleBarTextEntity = world->CreateEntity(editor->GetEditorScene(), "TitleBarText");
        auto titleBarText = world->AddComponent<se::ui::components::TextComponent>(titleBarTextEntity);
        titleBarText->font = style::FontPath;
        titleBarText->fontSize = style::FontSize;
        titleBarText->text = "Show UI";
        auto titleBarTextTransform = world->AddComponent<se::ui::components::RectTransformComponent>(titleBarTextEntity);
        titleBarTextTransform->minX = 82;
        titleBarTextTransform->minY = 8;
        titleBarTextTransform->maxY = 26;
        titleBarTextTransform->anchors = { 1.f, 1.f, 0.f, 0.f };
        world->AddComponent<se::ui::components::WidgetComponent>(titleBarTextEntity);
        world->AddChild(titleArea, titleBarTextEntity);

        m_UIVisibleCheckBox = util::CreateCheckBox(titleArea, m_UIVisible, [this, world]()
        {
            m_UIVisible = !m_UIVisible;
            world->SetUIVisibility(m_UIVisible);
            util::SetCheckBoxChecked(m_UIVisibleCheckBox, m_UIVisible);
        });
        auto innerTransform = world->GetComponent<se::ui::components::RectTransformComponent>(m_UIVisibleCheckBox.entity);
        innerTransform->anchors = { .left = 1.f, .right = 1.f, .top = 0.f, .bottom = 0.f };
        innerTransform->minY = 6;
        innerTransform->minX = 24;
        innerTransform->maxY = 24;
        innerTransform->maxX = 6;
        m_ToolbarEntities = { titleBarTextEntity, m_UIVisibleCheckBox.entity };
        CreatePlayFrame();
    }

    void ViewportWindow::CreatePlayFrame()
    {
        auto* world = Application::Get()->GetWorld();
        m_PlayFrame = world->CreateEntity(m_Editor->GetEditorScene(), "Play Frame");
        auto* rect = world->AddComponent<se::ui::components::RectTransformComponent>(m_PlayFrame);
        rect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        world->AddComponent<se::ui::components::WidgetComponent>(m_PlayFrame)->visibility = se::ui::Visibility::Collapsed;

        constexpr float width = 2.f;
        const math::Vec4 corners = {};
        const math::Vec4 border = { style::PlayingColour.x, style::PlayingColour.y, style::PlayingColour.z, 1.f };
        const math::Vec4 fill = { border.x, border.y, border.z, 0.f };
        const auto material = std::make_shared<render::MaterialInstance>("/engine_assets/materials/editor_card.sass");
        material->SetUniform("border_width", 1, &width);
        material->SetUniform("corner_radius", 1, &corners);
        material->SetUniform("border_color", 1, &border);
        material->SetUniform("fill_color", 1, &fill);
        world->AddComponent<se::ui::components::ImageComponent>(m_PlayFrame)->materialInstance = material;
        world->AddChild(m_Window, m_PlayFrame);
    }

    void ViewportWindow::UpdatePlayFrame() const
    {
        const bool playing = m_Editor->InGameMode() && !m_Editor->GetModeManager().IsEditingAsset();
        auto* world = Application::Get()->GetWorld();
        const auto visibility = playing ? se::ui::Visibility::Visible : se::ui::Visibility::Collapsed;
        if (world->GetComponent<se::ui::components::WidgetComponent>(m_PlayFrame)->visibility != visibility)
        {
            profiler::util::SetWidgetVisibility(world, m_PlayFrame, visibility);
            world->GetComponent<se::ui::components::RectTransformComponent>(m_Window)->needsLayout = true;
        }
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
}
