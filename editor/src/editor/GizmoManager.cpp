#include "GizmoManager.h"
#include "engine/render/Renderer.h"

#include "Transactions.h"
#include "components/RotationGizmoComponent.h"
#include "components/TransformGizmoComponent.h"
#include "components/UIResizeGizmoComponent.h"
#include "engine/asset/AssetManager.h"
#include "engine/input/InputComponent.h"
#include "engine/input/InputUtil.h"
#include "engine/render/Material.h"
#include "engine/render/MaterialInstance.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/util/RectTransformUtil.h"
#include "platform/IWindow.h"
#include "platform/MouseCursorUtil.h"
#include "engine/ecs/ecs_fwd.h"
#include "engine/ecs/components/MeshComponent.h"
#include "engine/ecs/components/TransformComponent.h"
#include "engine/geo/util/MeshUtil.h"

namespace se::editor
{
    namespace
    {
        constexpr float UIHandleSize = 10.f;
        constexpr float UILineThickness = 1.f;
        constexpr float UIDragThreshold = 4.f;
        constexpr float UIAnchorHandleSize = 16.f;
        constexpr float UIAnchorSnapDistance = 6.f;

        void PlaceUIElement(const ecs::Id& entity,
                            const se::ui::Rect& parent,
                            const int layer,
                            math::Vec2 topLeft,
                            math::Vec2 bottomRight,
                            const bool visible)
        {
            auto* app = Application::Get();
            auto* world = app->GetWorld();
            world->GetComponent<se::ui::components::WidgetComponent>(entity)->visibility =
                visible ? se::ui::Visibility::Visible : se::ui::Visibility::Hidden;
            if (!visible)
            {
                return;
            }

            auto* transform = world->GetComponent<se::ui::components::RectTransformComponent>(entity);
            const float scale = app->GetWindow()->GetContentScale();
            topLeft -= math::Vec2(parent.topLeft);
            bottomRight -= math::Vec2(parent.topLeft);
            transform->minX = topLeft.x / scale;
            transform->minY = topLeft.y / scale;
            transform->maxX = bottomRight.x / scale;
            transform->maxY = bottomRight.y / scale;
            transform->rect = se::ui::util::CalculateScreenSpaceRect(*transform, parent);
            transform->layer = layer;
        }

        ecs::Id CreateUIElement(const std::string& name, const ecs::Id& parent)
        {
            auto* app = Application::Get();
            auto* world = app->GetWorld();
            const ecs::Id entity = world->CreateEntity(app->GetEditor()->GetEditorScene(), name);
            world->AddComponent<se::ui::components::RectTransformComponent>(entity);
            world->AddComponent<se::ui::components::WidgetComponent>(entity);
            world->AddChild(parent, entity);
            return entity;
        }
    }

    static float SnapAnchor(const float value, const std::initializer_list<float> targets, const float tolerance)
    {
        float result = value;
        float closest = tolerance;
        for (const float target : targets)
        {
            if (const float distance = std::abs(value - target); distance <= closest)
            {
                result = target;
                closest = distance;
            }
        }
        return result;
    }

    void GizmoManager::CreateGizmo()
    {
        switch (m_GizmoType)
        {
            case GizmoType::Translate:
                CreateTranslateGizmo();
                break;
            case GizmoType::Rotate:
                CreateRotationGizmo();
                break;
            default:
                SPARK_ASSERT(false, "GizmoManager::CreateGizmo - Unsupported gizmo type.");
        }
    }

    void GizmoManager::DestroyGizmo()
    {
        if (m_Gizmo != ecs::InvalidEntity)
        {
            Application::Get()->GetWorld()->DestroyEntity(m_Gizmo);
            m_Gizmo = ecs::InvalidEntity;
            m_GizmoAxisEntities.clear();
        }
        m_Moving = false;
    }

    void GizmoManager::SetGizmoType(const GizmoType type)
    {
        if (m_GizmoType != type)
        {
            DestroyGizmo();
            m_GizmoType = type;
        }
    }

    void GizmoManager::CreateTranslateGizmo()
    {
        auto* app = Application::Get();
        auto* world = app->GetWorld();
        const auto* editor = app->GetEditor();

        m_Gizmo = world->CreateEntity(editor->GetEditorScene(), "Translate Gizmo");
        world->AddComponent<ecs::components::TransformComponent>(m_Gizmo);

        CreateTranslateGizmoAxis(components::GizmoAxis::Forward);
        CreateTranslateGizmoAxis(components::GizmoAxis::Right);
        CreateTranslateGizmoAxis(components::GizmoAxis::Up);
    }

    void GizmoManager::CreateTranslateGizmoAxis(components::GizmoAxis axis)
    {
        auto* app = Application::Get();
        auto* world = app->GetWorld();
        const auto* editor = app->GetEditor();

        const auto entity = world->CreateEntity(editor->GetEditorScene(), std::format("Translate Gizmo {}", reflect::EnumResolver<components::GizmoAxis>::Get()->ToString(axis)));
        const auto meshComp = world->AddComponent<ecs::components::MeshComponent>(entity);
        meshComp->materialAsset = "/engine_assets/materials/gizmo.sass";
        meshComp->model = "/engine_assets/models/translate_handle.sass";
        meshComp->renderLayer = -1;
        const auto transform = world->AddComponent<ecs::components::TransformComponent>(entity);
        const auto gizmo = world->AddComponent<components::TransformGizmoComponent>(entity);
        switch (axis)
        {
            case components::GizmoAxis::Forward:
                gizmo->color = math::Vec4(0.f, 0.f, 1.f, .6f);
                transform->pos.z = .5f;
                transform->scale = .5f;
                break;
            case components::GizmoAxis::Right:
                gizmo->color = math::Vec4(1.f, 0.f, 0.f, .6f);
                transform->rot.y = 90;
                transform->pos.x = .5f;
                transform->scale = .5f;
                break;
            case components::GizmoAxis::Up:
                gizmo->color = math::Vec4(0.f, 1.f, 0.f, .6f);
                transform->rot.x = 270;
                transform->pos.y = .5f;
                transform->scale = .5f;
                break;
        }
        gizmo->axis = axis;
        gizmo->onMove.Subscribe([this, world, axis](math::Vec3 worldPos)
        {
            const auto transform = world->GetComponent<ecs::components::TransformComponent>(m_Gizmo);

            switch (axis)
            {
                case components::GizmoAxis::Forward:
                    worldPos.x = transform->pos.x;
                    worldPos.y = transform->pos.y;
                    worldPos.z -= .5f;
                    break;
                case components::GizmoAxis::Right:
                    worldPos.y = transform->pos.y;
                   worldPos.z = transform->pos.z;
                   worldPos.x -= .5f;
                    break;
                case components::GizmoAxis::Up:
                    worldPos.x = transform->pos.x;
                    worldPos.y -= .5f;
                    worldPos.z = transform->pos.z;
                    break;
            }

            const ecs::Id selected = Application::Get()->GetEditor()->GetSelectedEntity();
            if (!HasTransform(selected))
            {
                return;
            }

            if (!m_Moving)
            {
                m_SelectedEntityInitialPosition = world->GetComponent<ecs::components::TransformComponent>(selected)->pos;
                m_Moving = true;
            }

            UpdateSelectedEntityTranslation(worldPos);
        });

        gizmo->onFinishMove.Subscribe([this, world, editor]()
        {
            const ecs::Id selected = editor->GetSelectedEntity();
            if (!m_Moving || !HasTransform(selected))
            {
                return;
            }
            m_Moving = false;

            const math::Vec3 pos = world->GetComponent<ecs::components::TransformComponent>(selected)->pos;
            Transactions::Get()->PushEntityAction({ selected },
            [pos](TransactionEntities& entities)
            {
                ApplyEntityPosition(entities[0], pos);
            },
            [initialPos = m_SelectedEntityInitialPosition](TransactionEntities& entities)
            {
                ApplyEntityPosition(entities[0], initialPos);
            });
        });

        world->AddChild(m_Gizmo, entity);
    }

    void GizmoManager::CreateRotationGizmo()
    {
        auto* app = Application::Get();
        auto* world = app->GetWorld();
        const auto* editor = app->GetEditor();

        m_Gizmo = world->CreateEntity(editor->GetEditorScene(), "Rotation Gizmo");
        world->AddComponent<ecs::components::TransformComponent>(m_Gizmo);

        const asset::StaticMesh quarterMesh = geo::util::CreateCircleMesh(1.f, 0.7f, 24, 0, 6);
        const asset::StaticMesh fullMesh = geo::util::CreateCircleMesh(1.f, 0.7f, 24);

        CreateRotationGizmoAxis(components::RotationAxis::X, quarterMesh, fullMesh);
        CreateRotationGizmoAxis(components::RotationAxis::Y, quarterMesh, fullMesh);
        CreateRotationGizmoAxis(components::RotationAxis::Z, quarterMesh, fullMesh);
    }

    void GizmoManager::CreateRotationGizmoAxis(components::RotationAxis axis,
                                               const asset::StaticMesh& quarterMesh,
                                               const asset::StaticMesh& fullMesh)
    {
        auto* app = Application::Get();
        auto* world = app->GetWorld();
        auto* editor = app->GetEditor();

        const auto entity = world->CreateEntity(editor->GetEditorScene(), std::format("Rotation Gizmo {}", reflect::EnumResolver<components::RotationAxis>::Get()->ToString(axis)));
        const auto mesh = world->AddComponent<ecs::components::MeshComponent>(entity);
        mesh->renderLayer = -1;
        const auto transform = world->AddComponent<ecs::components::TransformComponent>(entity);
        const auto gizmo = world->AddComponent<components::RotationGizmoComponent>(entity);
        switch (axis)
        {
            case components::RotationAxis::X:
                gizmo->color = math::Vec4(1.f, 0.f, 0.f, .6f);
                gizmo->selectedColor = math::Vec4(1.f, 0.f, 0.f, .3f);
                transform->rot.y = -90;
                mesh->materialAsset = "/engine_assets/materials/rotation_gizmo_x.sass";
                break;
            case components::RotationAxis::Y:
                gizmo->color = math::Vec4(0.f, 1.f, 0.f, .6f);
                gizmo->selectedColor = math::Vec4(0.f, 1.f, 0.f, .3f);
                transform->rot.x = 90;
                mesh->materialAsset = "/engine_assets/materials/rotation_gizmo_y.sass";
                break;
            case components::RotationAxis::Z:
                gizmo->color = math::Vec4(0.f, 0.f, 1.f, .6f);
                gizmo->selectedColor = math::Vec4(0.f, 0.f, 1.f, .3f);
                mesh->materialAsset = "/engine_assets/materials/rotation_gizmo_z.sass";
                break;
        }

        gizmo->axis = axis;
        gizmo->onRotate.Subscribe([this, axis, editor](const float angle)
        {
            const ecs::Id selected = editor->GetSelectedEntity();
            const math::Vec3 initialRotation = m_SelectedEntityInitialRotation;
            Transactions::Get()->PushEntityAction({ selected },
            [initialRotation, axis, angle](TransactionEntities& entities)
            {
                ApplyEntityRotation(entities[0], initialRotation, axis, angle);
            },
            [initialRotation, axis, angle](TransactionEntities& entities)
            {
                ApplyEntityRotation(entities[0], initialRotation, axis, -angle);
            });
        });
        gizmo->onBeginRotate.Subscribe([this, world, axis, editor]
        {
            if (const ecs::Id selected = editor->GetSelectedEntity(); HasTransform(selected))
            {
                m_SelectedEntityInitialRotation = world->GetComponent<ecs::components::TransformComponent>(selected)->rot;
            }
            SetHideOtherGizmoAxis(axis, false);
        });
        gizmo->onFinishRotate.Subscribe([this, axis]()
        {
            SetHideOtherGizmoAxis(axis, true);
        });

        gizmo->quarterVertBuffer = render::Renderer::Get<render::Renderer>()->CreateVertexBuffer(quarterMesh);
        gizmo->quarterIndexBuffer = render::Renderer::Get<render::Renderer>()->CreateIndexBuffer(quarterMesh);
        gizmo->quarterOBB = quarterMesh.obb;

        gizmo->fullVertBuffer = render::Renderer::Get<render::Renderer>()->CreateVertexBuffer(fullMesh);
        gizmo->fullIndexBuffer = render::Renderer::Get<render::Renderer>()->CreateIndexBuffer(fullMesh);
        gizmo->fullOBB = fullMesh.obb;

        mesh->vertexBuffer = gizmo->quarterVertBuffer;
        mesh->indexBuffer = gizmo->quarterIndexBuffer;
        mesh->obb = gizmo->quarterOBB;

        world->AddChild(m_Gizmo, entity);
        m_GizmoAxisEntities.push_back(entity);
    }

    void GizmoManager::SetHideOtherGizmoAxis(const components::RotationAxis axis,
                                             const bool visible) const
    {
        auto* world = Application::Get()->GetWorld();
        for (const auto& entity: m_GizmoAxisEntities)
        {
            const auto* gizmoComp = world->GetComponent<components::RotationGizmoComponent>(entity);
            auto* meshComp = world->GetComponent<ecs::components::MeshComponent>(entity);

            if (gizmoComp->axis == axis)
            {
                meshComp->visible = true;
                continue;
            }

            meshComp->visible = visible;
        }
    }

    void GizmoManager::UpdateSelectedEntityTranslation(const math::Vec3& worldPos)
    {
        auto* app = Application::Get();
        auto* world = app->GetWorld();
        const auto* editor = app->GetEditor();

        auto* selectedEntityTransform = world->GetComponent<ecs::components::TransformComponent>(editor->GetSelectedEntity());
        if (const ecs::Id& parent = world->GetParent(editor->GetSelectedEntity()); parent != ecs::InvalidEntity && world->HasComponent<ecs::components::TransformComponent>(parent))
        {
            const auto* selectedEntityParentTransform = world->GetComponent<ecs::components::TransformComponent>(parent);
            const auto localPos = math::Inverse(selectedEntityParentTransform->worldTransform) * math::Vec4(worldPos, 1);
            selectedEntityTransform->pos = localPos;
        }
        else
        {
            selectedEntityTransform->pos = worldPos;
        }

        SnapGizmoToSelectedEntity();
    }

    bool GizmoManager::HasTransform(const ecs::Id& entity)
    {
        auto* world = Application::Get()->GetWorld();
        return entity != ecs::InvalidEntity &&
               world->IsAlive(entity) &&
               world->HasComponent<ecs::components::TransformComponent>(entity);
    }

    void GizmoManager::ApplyEntityPosition(const ecs::Id& entity, const math::Vec3& pos)
    {
        if (HasTransform(entity))
        {
            Application::Get()->GetWorld()->GetComponent<ecs::components::TransformComponent>(entity)->pos = pos;
        }
    }

    void GizmoManager::ApplyEntityRotation(const ecs::Id& entity,
                                           const math::Vec3& initialRotation,
                                           const components::RotationAxis axis,
                                           const float angle)
    {
        if (!HasTransform(entity))
        {
            return;
        }

        const auto selectedEntityTransform = Application::Get()->GetWorld()->GetComponent<ecs::components::TransformComponent>(entity);

        math::Vec3 vectorAxis;
        switch (axis)
        {
            case components::RotationAxis::X:
                vectorAxis = math::Vec3(1.0f, 0.0f, 0.0f);
                break;
            case components::RotationAxis::Y:
                vectorAxis = math::Vec3(0.0f, 1.0f, 0.0f);
                break;
            case components::RotationAxis::Z:
                vectorAxis = math::Vec3(0.0f, 0.0f, 1.0f);
                break;
        }

        math::Mat4 mat = math::Rotation(initialRotation);
        const math::Mat4 axisRotationMatrix = math::Rotate(math::Mat4(), angle, vectorAxis);
        mat = axisRotationMatrix * mat;
        selectedEntityTransform->rot = math::EulerFromMat4(mat);
    }

    void GizmoManager::SnapGizmoToSelectedEntity()
    {
        auto* app = Application::Get();
        auto* world = app->GetWorld();
        const auto* editor = app->GetEditor();

        const auto selectedEntityTransform = world->GetComponent<ecs::components::TransformComponent>(editor->GetSelectedEntity());
        const auto gizmoTransform = world->GetComponent<ecs::components::TransformComponent>(m_Gizmo);
        if (const ecs::Id& parent = world->GetParent(editor->GetSelectedEntity()); parent != ecs::InvalidEntity && world->HasComponent<ecs::components::TransformComponent>(parent))
        {
            const auto selectedEntityParentTransform = world->GetComponent<ecs::components::TransformComponent>(parent);
            const auto localPos = selectedEntityParentTransform->worldTransform * math::Vec4(selectedEntityTransform->pos, 1);
            gizmoTransform->pos = localPos;
        }
        else
        {
            gizmoTransform->pos = selectedEntityTransform->pos;
        }
    }

    void GizmoManager::UpdateTransformGizmo()
    {
        const auto* editor = Application::Get()->GetEditor();
        if (editor->InGameMode() || !HasTransform(editor->GetSelectedEntity()))
        {
            DestroyGizmo();
            return;
        }

        if (m_Gizmo == ecs::InvalidEntity)
        {
            CreateGizmo();
        }
        SnapGizmoToSelectedEntity();
    }

    void GizmoManager::Update()
    {
        UpdateTransformGizmo();

        const ecs::Id selected = Application::Get()->GetEditor()->GetSelectedEntity();
        const ecs::Id target = CanResize(selected) ? selected : ecs::Id(ecs::InvalidEntity);
        if (target != m_ResizeTarget)
        {
            DestroyUIGizmo();
            m_ResizeTarget = target;
        }

        UpdateUIGizmo();
        UpdateUIGizmoCursor();
    }

    bool GizmoManager::CanResize(const ecs::Id& entity) const
    {
        auto* app = Application::Get();
        auto* world = app->GetWorld();
        const auto* editor = app->GetEditor();

        if (editor->InGameMode() || entity == ecs::InvalidEntity || !world->IsAlive(entity))
        {
            return false;
        }

        const bool inPrefabScene = *entity.scene == editor->GetModeManager().GetAssetScene();
        if (*entity.scene == editor->GetEditorScene() || inPrefabScene != (editor->GetModeManager().IsEditingAsset()))
        {
            return false;
        }

        return world->HasComponent<se::ui::components::RectTransformComponent>(entity);
    }

    void GizmoManager::CreateUIGizmo(const ecs::Id& parent)
    {
        auto* world = Application::Get()->GetWorld();

        m_UIGizmo = CreateUIElement("UI Resize Gizmo", parent);
        world->GetComponent<se::ui::components::RectTransformComponent>(m_UIGizmo)->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };

        const auto lineMaterial = asset::AssetManager::Get()->GetAsset<render::Material>("/engine_assets/materials/editor_runtime_flat_color.sass");
        const math::Vec4 lineColor(0.25f, 0.6f, 1.f, 1.f);
        for (auto& edge : m_UIGizmoEdges)
        {
            edge = CreateUIElement("UI Resize Gizmo Edge", m_UIGizmo);
            auto* image = world->AddComponent<se::ui::components::ImageComponent>(edge);
            image->materialInstance = std::make_shared<render::MaterialInstance>(lineMaterial);
            image->materialInstance->SetUniform("uniform_color", 1, &lineColor);
        }

        m_UIGizmoMoveArea = CreateUIGizmoHandle("UI Move Gizmo", math::IntVec2(0, 0));

        const std::array<math::IntVec2, UIAnchorHandleCount> anchorDirections = {
            math::IntVec2(-1, -1),
            math::IntVec2(1, -1),
            math::IntVec2(-1, 1),
            math::IntVec2(1, 1),
            math::IntVec2(0, 0)
        };
        for (int i = 0; i < UIAnchorHandleCount; ++i)
        {
            m_UIAnchorHandles[i] = CreateUIAnchorHandle(anchorDirections[i]);
        }

        const std::array<math::IntVec2, UIHandleCount> directions = {
            math::IntVec2(-1, -1),
            math::IntVec2(1, -1),
            math::IntVec2(-1, 1),
            math::IntVec2(1, 1),
            math::IntVec2(0, -1),
            math::IntVec2(0, 1),
            math::IntVec2(-1, 0),
            math::IntVec2(1, 0)
        };
        for (int i = 0; i < UIHandleCount; ++i)
        {
            m_UIGizmoHandles[i] = CreateUIGizmoHandle("UI Resize Gizmo Handle", directions[i]);
        }
    }

    ecs::Id GizmoManager::CreateUIGizmoHandle(const std::string& name, const math::IntVec2& direction)
    {
        auto* world = Application::Get()->GetWorld();

        const bool isMoveArea = direction.x == 0 && direction.y == 0;
        const ecs::Id entity = CreateUIElement(name, m_UIGizmo);
        if (!isMoveArea)
        {
            world->AddComponent<se::ui::components::ImageComponent>(entity)->texture = "/engine_assets/textures/editor_resize_handle.sass";
        }
        auto* gizmo = world->AddComponent<components::UIResizeGizmoComponent>(entity);
        gizmo->direction = direction;
        gizmo->priority = isMoveArea ? components::UIResizeGizmoComponent::LowestPriority : 0;
        gizmo->onResize.Subscribe([this, direction](const math::IntVec2 mouseDelta)
        {
            ResizeSelectedRect(direction, mouseDelta);
        });
        gizmo->onFinishResize.Subscribe([this, world, entity, isMoveArea]()
        {
            if (isMoveArea && !m_Resizing)
            {
                m_UIClick = world->GetComponent<components::UIResizeGizmoComponent>(entity)->pressPosition;
            }
            FinishResize();
        });
        return entity;
    }

    ecs::Id GizmoManager::CreateUIAnchorHandle(const math::IntVec2& direction)
    {
        auto* world = Application::Get()->GetWorld();

        std::string texture = "/engine_assets/textures/editor_anchor_center.sass";
        if (direction.x != 0)
        {
            texture = std::format("/engine_assets/textures/editor_anchor_{}_{}.sass",
                direction.y < 0 ? "top" : "bottom",
                direction.x < 0 ? "left" : "right");
        }

        const ecs::Id entity = CreateUIElement("UI Anchor Gizmo Handle", m_UIGizmo);
        world->AddComponent<se::ui::components::ImageComponent>(entity)->texture = texture;
        auto* gizmo = world->AddComponent<components::UIResizeGizmoComponent>(entity);
        gizmo->direction = direction;
        gizmo->priority = 1;
        gizmo->onResize.Subscribe([this, direction](const math::IntVec2 mouseDelta)
        {
            MoveSelectedAnchors(direction, mouseDelta);
        });
        gizmo->onFinishResize.Subscribe([this]()
        {
            FinishResize();
        });
        return entity;
    }

    void GizmoManager::DestroyUIGizmo()
    {
        FinishResize();
        if (m_UIGizmo != ecs::InvalidEntity)
        {
            Application::Get()->GetWorld()->DestroyEntity(m_UIGizmo);
            m_UIGizmo = ecs::InvalidEntity;
        }
    }

    void GizmoManager::UpdateUIGizmo()
    {
        auto* app = Application::Get();
        auto* world = app->GetWorld();
        const auto* editor = app->GetEditor();

        const ecs::Id viewport = editor->GetViewportImage();
        if (m_ResizeTarget == ecs::InvalidEntity || viewport == ecs::InvalidEntity || !editor->IsGameUIVisible())
        {
            DestroyUIGizmo();
            return;
        }

        const auto* viewportTransform = world->GetComponent<se::ui::components::RectTransformComponent>(viewport);
        const math::IntVec2 gameSize = app->GetGameViewportSize();
        const se::ui::Rect targetRect = world->GetComponent<se::ui::components::RectTransformComponent>(m_ResizeTarget)->rect;
        m_ViewportRect = viewportTransform->rect;
        const int layer = viewportTransform->layer;

        const bool awaitingLayout = targetRect.topLeft.x == std::numeric_limits<int>::max() ||
                                    m_ViewportRect.size.x <= 0 || m_ViewportRect.size.y <= 0 ||
                                    gameSize.x <= 0 || gameSize.y <= 0;
        if (awaitingLayout)
        {
            DestroyUIGizmo();
            return;
        }

        if (m_UIGizmo == ecs::InvalidEntity)
        {
            CreateUIGizmo(viewport);
        }

        const auto toScreen = [this, &gameSize](const math::Vec2& pos)
        {
            return math::Vec2(
                m_ViewportRect.topLeft.x + pos.x * m_ViewportRect.size.x / gameSize.x,
                m_ViewportRect.topLeft.y + pos.y * m_ViewportRect.size.y / gameSize.y);
        };

        const math::Vec2 min = toScreen(math::Vec2(targetRect.topLeft));
        const math::Vec2 max = toScreen(math::Vec2(targetRect.topLeft + targetRect.size));
        const math::Vec2 viewportMin(m_ViewportRect.topLeft);
        const math::Vec2 viewportMax(m_ViewportRect.topLeft + m_ViewportRect.size);
        const float contentScale = app->GetWindow()->GetContentScale();
        const float halfLine = UILineThickness * contentScale * 0.5f;
        const float halfHandle = UIHandleSize * contentScale * 0.5f;

        const auto placeEdge = [&](const ecs::Id& entity, math::Vec2 topLeft, math::Vec2 bottomRight)
        {
            topLeft = math::Vec2(std::max(topLeft.x, viewportMin.x), std::max(topLeft.y, viewportMin.y));
            bottomRight = math::Vec2(std::min(bottomRight.x, viewportMax.x), std::min(bottomRight.y, viewportMax.y));
            PlaceUIElement(entity, m_ViewportRect, layer, topLeft, bottomRight,
                bottomRight.x > topLeft.x && bottomRight.y > topLeft.y);
        };

        placeEdge(m_UIGizmoEdges[0], { min.x - halfLine, min.y - halfLine }, { max.x + halfLine, min.y + halfLine });
        placeEdge(m_UIGizmoEdges[1], { min.x - halfLine, max.y - halfLine }, { max.x + halfLine, max.y + halfLine });
        placeEdge(m_UIGizmoEdges[2], { min.x - halfLine, min.y - halfLine }, { min.x + halfLine, max.y + halfLine });
        placeEdge(m_UIGizmoEdges[3], { max.x - halfLine, min.y - halfLine }, { max.x + halfLine, max.y + halfLine });

        placeEdge(m_UIGizmoMoveArea, min, max);

        const se::ui::Rect parentRect = util::GetParentRect(m_ResizeTarget);
        const se::ui::Anchors anchors = world->GetComponent<se::ui::components::RectTransformComponent>(m_ResizeTarget)->anchors;
        const bool anchorsEditable = util::AreAnchorsEditable(m_ResizeTarget);
        const bool pointAnchor = anchors.left == anchors.right && anchors.top == anchors.bottom;
        const float anchorSize = UIAnchorHandleSize * contentScale;
        for (const auto& handle : m_UIAnchorHandles)
        {
            const math::IntVec2 direction = world->GetComponent<components::UIResizeGizmoComponent>(handle)->direction;
            const bool isCenter = direction.x == 0;
            const math::Vec2 position = toScreen(math::Vec2(parentRect.topLeft) + math::Vec2(parentRect.size) * math::Vec2(
                direction.x > 0 ? anchors.right : anchors.left,
                direction.y > 0 ? anchors.bottom : anchors.top));

            math::Vec2 topLeft(position.x - halfHandle, position.y - halfHandle);
            math::Vec2 bottomRight(position.x + halfHandle, position.y + halfHandle);
            if (!isCenter)
            {
                topLeft = math::Vec2(
                    direction.x < 0 ? position.x - anchorSize : position.x,
                    direction.y < 0 ? position.y - anchorSize : position.y);
                bottomRight = math::Vec2(topLeft.x + anchorSize, topLeft.y + anchorSize);
            }

            PlaceUIElement(handle, m_ViewportRect, layer, topLeft, bottomRight,
                anchorsEditable && (!isCenter || pointAnchor) && m_ViewportRect.Contains(math::IntVec2(position)));
        }

        for (const auto& handle : m_UIGizmoHandles)
        {
            const auto* gizmo = world->GetComponent<components::UIResizeGizmoComponent>(handle);
            const math::IntVec2 direction = gizmo->direction;
            const math::Vec2 position(
                direction.x < 0 ? min.x : direction.x > 0 ? max.x : (min.x + max.x) * 0.5f,
                direction.y < 0 ? min.y : direction.y > 0 ? max.y : (min.y + max.y) * 0.5f);

            PlaceUIElement(handle, m_ViewportRect, layer,
                { position.x - halfHandle, position.y - halfHandle },
                { position.x + halfHandle, position.y + halfHandle },
                m_ViewportRect.Contains(math::IntVec2(position)));
        }
    }

    void GizmoManager::UpdateUIGizmoCursor()
    {
        auto* world = Application::Get()->GetWorld();

        math::IntVec2 direction(0, 0);
        if (m_UIGizmo != ecs::InvalidEntity)
        {
            bool dragging = false;
            const auto findDirection = [world, &direction, &dragging](const auto& handles)
            {
                for (const auto& handle : handles)
                {
                    const auto* gizmo = world->GetComponent<components::UIResizeGizmoComponent>(handle);
                    if (!dragging && (gizmo->mouseDown || gizmo->hovered))
                    {
                        direction = gizmo->direction;
                        dragging = gizmo->mouseDown;
                    }
                }
            };
            findDirection(m_UIAnchorHandles);
            findDirection(m_UIGizmoHandles);
        }

        if (direction.x != 0 || direction.y != 0)
        {
            MouseCursor cursor = direction.x != 0 ? MouseCursor::ResizeLeftRight : MouseCursor::ResizeUpDown;
            if (direction.x != 0 && direction.y != 0)
            {
                cursor = direction.x == direction.y ? MouseCursor::ResizeTopLeftBottomRight : MouseCursor::ResizeTopRightBottomLeft;
            }

            MouseCursorUtil::SetMouseCursor(cursor);
            m_ShowingResizeCursor = true;
        }
        else if (m_ShowingResizeCursor)
        {
            MouseCursorUtil::SetMouseCursor(MouseCursor::Arrow);
            m_ShowingResizeCursor = false;
        }
    }

    void GizmoManager::ResizeSelectedRect(const math::IntVec2& direction, const math::IntVec2& mouseDelta)
    {
        auto* app = Application::Get();
        auto* world = app->GetWorld();

        if (!CanResize(m_ResizeTarget) || m_ViewportRect.size.x <= 0 || m_ViewportRect.size.y <= 0)
        {
            return;
        }

        const auto* transform = world->GetComponent<se::ui::components::RectTransformComponent>(m_ResizeTarget);
        const util::RectPlacement current = util::GetRectPlacement(m_ResizeTarget);
        const float contentScale = app->GetWindow()->GetContentScale();
        const bool move = direction.x == 0 && direction.y == 0;
        const float threshold = UIDragThreshold * contentScale;
        if (move && !m_Resizing &&
            std::abs(static_cast<float>(mouseDelta.x)) < threshold &&
            std::abs(static_cast<float>(mouseDelta.y)) < threshold)
        {
            return;
        }

        if (!m_Resizing)
        {
            m_StartPlacement = current;
            m_StartRect = transform->rect;
            m_Resizing = true;
        }

        const math::IntVec2 gameSize = app->GetGameViewportSize();
        math::Vec2 delta(
            static_cast<float>(mouseDelta.x * gameSize.x) / m_ViewportRect.size.x,
            static_cast<float>(mouseDelta.y * gameSize.y) / m_ViewportRect.size.y);

        const float maxShrinkX = std::max(static_cast<float>(m_StartRect.size.x) - contentScale, 0.f);
        const float maxShrinkY = std::max(static_cast<float>(m_StartRect.size.y) - contentScale, 0.f);
        const auto& anchors = transform->anchors;
        util::RectPlacement offsets = m_StartPlacement;

        if (move)
        {
            offsets.minX += util::OffsetSign(anchors.left) * delta.x / contentScale;
            offsets.maxX += util::OffsetSign(anchors.right) * delta.x / contentScale;
            offsets.minY += util::OffsetSign(anchors.top) * delta.y / contentScale;
            offsets.maxY += util::OffsetSign(anchors.bottom) * delta.y / contentScale;
        }

        if (direction.x < 0)
        {
            delta.x = std::min(delta.x, maxShrinkX);
            offsets.minX += util::OffsetSign(anchors.left) * delta.x / contentScale;
        }
        else if (direction.x > 0)
        {
            delta.x = std::max(delta.x, -maxShrinkX);
            offsets.maxX += util::OffsetSign(anchors.right) * delta.x / contentScale;
        }

        if (direction.y < 0)
        {
            delta.y = std::min(delta.y, maxShrinkY);
            offsets.minY += util::OffsetSign(anchors.top) * delta.y / contentScale;
        }
        else if (direction.y > 0)
        {
            delta.y = std::max(delta.y, -maxShrinkY);
            offsets.maxY += util::OffsetSign(anchors.bottom) * delta.y / contentScale;
        }

        if (offsets != current)
        {
            util::ApplyRectPlacement(m_ResizeTarget, offsets);
        }
    }

    void GizmoManager::MoveSelectedAnchors(const math::IntVec2& direction, const math::IntVec2& mouseDelta)
    {
        auto* app = Application::Get();

        if (!CanResize(m_ResizeTarget) || !util::AreAnchorsEditable(m_ResizeTarget) ||
            m_ViewportRect.size.x <= 0 || m_ViewportRect.size.y <= 0)
        {
            return;
        }

        const se::ui::Rect parentRect = util::GetParentRect(m_ResizeTarget);
        if (parentRect.size.x <= 0 || parentRect.size.y <= 0)
        {
            return;
        }

        const float contentScale = app->GetWindow()->GetContentScale();
        const float threshold = UIDragThreshold * contentScale;
        if (!m_Resizing &&
            std::abs(static_cast<float>(mouseDelta.x)) < threshold &&
            std::abs(static_cast<float>(mouseDelta.y)) < threshold)
        {
            return;
        }

        const util::RectPlacement current = util::GetRectPlacement(m_ResizeTarget);
        if (!m_Resizing)
        {
            m_StartPlacement = current;
            m_Resizing = true;
        }

        const math::IntVec2 gameSize = app->GetGameViewportSize();
        const math::Vec2 parentScreenSize(
            static_cast<float>(parentRect.size.x * m_ViewportRect.size.x) / gameSize.x,
            static_cast<float>(parentRect.size.y * m_ViewportRect.size.y) / gameSize.y);
        const math::Vec2 delta(mouseDelta.x / parentScreenSize.x, mouseDelta.y / parentScreenSize.y);
        const math::Vec2 tolerance(
            UIAnchorSnapDistance * contentScale / parentScreenSize.x,
            UIAnchorSnapDistance * contentScale / parentScreenSize.y);

        const se::ui::Anchors& start = m_StartPlacement.anchors;
        se::ui::Anchors anchors = start;
        if (direction.x < 0)
        {
            anchors.left = SnapAnchor(std::clamp(start.left + delta.x, 0.f, std::max(start.right, 0.f)),
                { 0.f, 0.5f, 1.f, start.right }, tolerance.x);
            anchors.left = std::min(anchors.left, start.right);
        }
        else if (direction.x > 0)
        {
            anchors.right = SnapAnchor(std::clamp(start.right + delta.x, std::min(start.left, 1.f), 1.f),
                { 0.f, 0.5f, 1.f, start.left }, tolerance.x);
            anchors.right = std::max(anchors.right, start.left);
        }
        else
        {
            anchors.left = anchors.right = SnapAnchor(std::clamp(start.left + delta.x, 0.f, 1.f), { 0.f, 0.5f, 1.f }, tolerance.x);
        }

        if (direction.y < 0)
        {
            anchors.top = SnapAnchor(std::clamp(start.top + delta.y, 0.f, std::max(start.bottom, 0.f)),
                { 0.f, 0.5f, 1.f, start.bottom }, tolerance.y);
            anchors.top = std::min(anchors.top, start.bottom);
        }
        else if (direction.y > 0)
        {
            anchors.bottom = SnapAnchor(std::clamp(start.bottom + delta.y, std::min(start.top, 1.f), 1.f),
                { 0.f, 0.5f, 1.f, start.top }, tolerance.y);
            anchors.bottom = std::max(anchors.bottom, start.top);
        }
        else
        {
            anchors.top = anchors.bottom = SnapAnchor(std::clamp(start.top + delta.y, 0.f, 1.f), { 0.f, 0.5f, 1.f }, tolerance.y);
        }

        const float width = parentRect.size.x / contentScale;
        const float height = parentRect.size.y / contentScale;
        const util::RectPlacement placement = {
            .anchors = anchors,
            .minX = util::RebaseOffset(m_StartPlacement.minX, start.left, anchors.left, width),
            .minY = util::RebaseOffset(m_StartPlacement.minY, start.top, anchors.top, height),
            .maxX = util::RebaseOffset(m_StartPlacement.maxX, start.right, anchors.right, width),
            .maxY = util::RebaseOffset(m_StartPlacement.maxY, start.bottom, anchors.bottom, height)
        };

        if (placement != current)
        {
            util::ApplyRectPlacement(m_ResizeTarget, placement);
        }
    }

    void GizmoManager::FinishResize()
    {
        if (!m_Resizing)
        {
            return;
        }
        m_Resizing = false;

        auto* world = Application::Get()->GetWorld();
        const ecs::Id entity = m_ResizeTarget;
        if (!world->IsAlive(entity))
        {
            return;
        }

        if (!world->HasComponent<se::ui::components::RectTransformComponent>(entity))
        {
            return;
        }

        const util::RectPlacement placement = util::GetRectPlacement(entity);
        if (placement == m_StartPlacement)
        {
            return;
        }

        Transactions::Get()->PushEntityAction({ entity },
        [placement](TransactionEntities& entities)
        {
            util::ApplyRectPlacement(entities[0], placement);
        },
        [startPlacement = m_StartPlacement](TransactionEntities& entities)
        {
            util::ApplyRectPlacement(entities[0], startPlacement);
        });
    }
}
