#pragma once

#include "editor/util/RectPlacementUtil.h"
#include "engine/ecs/ecs_fwd.h"
#include "engine/math/math.h"
#include "engine/math/Vec3.h"
#include "engine/ui/Rect.h"

namespace se::asset
{
    struct StaticMesh;
}

namespace se::editor
{
    namespace components
    {
        enum class GizmoAxis;
        enum class RotationAxis;
    }

    enum class GizmoType
    {
        Translate,
        Rotate
    };

    class GizmoManager
    {
    public:
        void CreateGizmo();
        void DestroyGizmo();
        GizmoType GetGizmoType() const { return m_GizmoType; }
        void SetGizmoType(GizmoType type);
        void Update();
        std::optional<math::IntVec2> TakeUIClick() { return std::exchange(m_UIClick, std::nullopt); }

    private:
        static constexpr int UIHandleCount = 8;
        static constexpr int UIEdgeCount = 4;
        static constexpr int UIAnchorHandleCount = 5;

        void CreateTranslateGizmo();
        void CreateTranslateGizmoAxis(components::GizmoAxis axis);
        void CreateRotationGizmo();
        void CreateRotationGizmoAxis(components::RotationAxis axis,
                                        const asset::StaticMesh& quarterMesh,
                                        const asset::StaticMesh& fullMesh);
        void SetHideOtherGizmoAxis(components::RotationAxis axis, bool visible) const;

        void UpdateSelectedEntityTranslation(const math::Vec3& worldPos);
        static void ApplyEntityPosition(const ecs::Id& entity, const math::Vec3& pos);
        static void ApplyEntityRotation(const ecs::Id& entity,
                                        const math::Vec3& initialRotation,
                                        components::RotationAxis axis,
                                        float angle);
        static bool HasTransform(const ecs::Id& entity);
        void UpdateTransformGizmo();
        void SnapGizmoToSelectedEntity();

        bool CanResize(const ecs::Id& entity) const;
        void CreateUIGizmo(const ecs::Id& parent);
        ecs::Id CreateUIGizmoHandle(const std::string& name, const math::IntVec2& direction);
        ecs::Id CreateUIAnchorHandle(const math::IntVec2& direction);
        void MoveSelectedAnchors(const math::IntVec2& direction, const math::IntVec2& mouseDelta);
        void DestroyUIGizmo();
        void UpdateUIGizmo();
        void UpdateUIGizmoCursor();
        void ResizeSelectedRect(const math::IntVec2& direction, const math::IntVec2& mouseDelta);
        void FinishResize();

        ecs::Id m_Gizmo = ecs::InvalidEntity;
        GizmoType m_GizmoType = GizmoType::Translate;
        std::vector<ecs::Id> m_GizmoAxisEntities = {};
        math::Vec3 m_SelectedEntityInitialPosition = {};
        math::Vec3 m_SelectedEntityInitialRotation = {};
        bool m_Moving = false;

        ecs::Id m_UIGizmo = ecs::InvalidEntity;
        std::array<ecs::Id, UIEdgeCount> m_UIGizmoEdges = {};
        std::array<ecs::Id, UIHandleCount> m_UIGizmoHandles = {};
        std::array<ecs::Id, UIAnchorHandleCount> m_UIAnchorHandles = {};
        ecs::Id m_UIGizmoMoveArea = ecs::InvalidEntity;
        std::optional<math::IntVec2> m_UIClick = std::nullopt;
        ecs::Id m_ResizeTarget = ecs::InvalidEntity;
        se::ui::Rect m_ViewportRect = {};
        util::RectPlacement m_StartPlacement = {};
        se::ui::Rect m_StartRect = {};
        bool m_Resizing = false;
        bool m_ShowingResizeCursor = false;
    };
}
