#include "ProfilerThreadLane.h"

#include <algorithm>
#include <initializer_list>

#include "engine/Application.h"
#include "engine/render/MaterialInstance.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/ui/components/MouseInputComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/TextComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "util/ColorUtil.h"
#include "util/LaneUtil.h"
#include "util/ProfilerWidgetUtil.h"

namespace se::editor::ui::profiler
{
    void ProfilerThreadLane::Create(const ecs::Id& graphContent, const ecs::Id& labelViewport, const size_t index)
    {
        auto* world = Application::Get()->GetWorld();
        const auto scene = Application::Get()->GetEditor()->GetEditorScene();

        m_Entity = world->CreateEntity(scene, "Profiler Thread Lane");
        auto* laneTransform = world->AddComponent<se::ui::components::RectTransformComponent>(m_Entity);
        laneTransform->anchors = { 0.f, 1.f, 0.f, 0.f };
        world->AddComponent<se::ui::components::WidgetComponent>(m_Entity);
        auto* laneImage = world->AddComponent<se::ui::components::ImageComponent>(m_Entity);
        laneImage->materialInstance = util::CreateBarMaterial(util::LaneBackgroundColor(index));
        world->AddChild(graphContent, m_Entity);

        m_LabelBackground = world->CreateEntity(scene, "Profiler Thread Label Background");
        auto* labelBackgroundTransform = world->AddComponent<se::ui::components::RectTransformComponent>(
            m_LabelBackground);
        labelBackgroundTransform->anchors = { 0.f, 0.f, 0.f, 0.f };
        labelBackgroundTransform->needsLayout = false;
        world->AddComponent<se::ui::components::WidgetComponent>(m_LabelBackground);
        auto* labelBackgroundImage = world->AddComponent<se::ui::components::ImageComponent>(
            m_LabelBackground);
        labelBackgroundImage->materialInstance = util::CreateBarMaterial(util::LaneBackgroundColor(index));
        world->AddChild(labelViewport, m_LabelBackground);

        m_Label = world->CreateEntity(scene, "Profiler Thread Name");
        auto* labelTransform = world->AddComponent<se::ui::components::RectTransformComponent>(m_Label);
        labelTransform->anchors = { 0.f, 0.f, 0.f, 0.f };
        labelTransform->needsLayout = false;
        auto* label = world->AddComponent<se::ui::components::TextComponent>(m_Label);
        label->font = "/engine_assets/fonts/CascadiaCode.sass";
        label->fontSize = 14;
        label->textColour = math::Vec3(1.f);
        label->wrap = se::ui::text::WrapMode::Crop;
        world->AddComponent<se::ui::components::WidgetComponent>(m_Label);
        world->AddChild(m_LabelBackground, m_Label);

        m_ResizeHandle = world->CreateEntity(scene, "Profiler Thread Resize Handle");
        auto* handleTransform = world->AddComponent<se::ui::components::RectTransformComponent>(m_ResizeHandle);
        handleTransform->anchors = { 0.f, 0.f, 0.f, 0.f };
        handleTransform->needsLayout = false;
        world->AddComponent<se::ui::components::WidgetComponent>(m_ResizeHandle);
        auto* handleImage = world->AddComponent<se::ui::components::ImageComponent>(m_ResizeHandle);
        handleImage->materialInstance = util::CreateBarMaterial(util::LaneResizeHandleColor());
        world->AddComponent<se::ui::components::MouseInputComponent>(m_ResizeHandle);
        world->AddChild(labelViewport, m_ResizeHandle);

        m_EventResizeHandle = world->CreateEntity(scene, "Profiler Event Resize Handle");
        auto* eventHandleTransform = world->AddComponent<se::ui::components::RectTransformComponent>(
            m_EventResizeHandle);
        eventHandleTransform->anchors = { 0.f, 0.f, 0.f, 0.f };
        eventHandleTransform->needsLayout = false;
        world->AddComponent<se::ui::components::WidgetComponent>(m_EventResizeHandle);
        auto* eventHandleImage = world->AddComponent<se::ui::components::ImageComponent>(
            m_EventResizeHandle);
        eventHandleImage->materialInstance = util::CreateBarMaterial(util::LaneResizeHandleColor());
        world->AddComponent<se::ui::components::MouseInputComponent>(m_EventResizeHandle);
        world->AddChild(m_Entity, m_EventResizeHandle);
    }

    void ProfilerThreadLane::Attach(const ecs::Id& pool, const ecs::Id& graphContent, const ecs::Id& labelViewport)
    {
        auto* world = Application::Get()->GetWorld();
        world->RemoveChild(pool, m_Entity);
        world->AddChild(graphContent, m_Entity);
        world->RemoveChild(pool, m_LabelBackground);
        world->AddChild(labelViewport, m_LabelBackground);
        world->RemoveChild(pool, m_ResizeHandle);
        world->AddChild(labelViewport, m_ResizeHandle);
    }

    void ProfilerThreadLane::Detach(const ecs::Id& pool, const ecs::Id& graphContent, const ecs::Id& labelViewport)
    {
        auto* world = Application::Get()->GetWorld();
        world->RemoveChild(graphContent, m_Entity);
        world->AddChild(pool, m_Entity);
        world->RemoveChild(labelViewport, m_LabelBackground);
        world->AddChild(pool, m_LabelBackground);
        world->RemoveChild(labelViewport, m_ResizeHandle);
        world->AddChild(pool, m_ResizeHandle);
    }

    void ProfilerThreadLane::Destroy()
    {
        auto* world = Application::Get()->GetWorld();
        world->DestroyEntity(m_Entity);
        world->DestroyEntity(m_LabelBackground);
        world->DestroyEntity(m_ResizeHandle);
    }

    void ProfilerThreadLane::Assign(const uint64_t threadId,
                                    const size_t index,
                                    const std::string& name,
                                    const float height)
    {
        auto* world = Application::Get()->GetWorld();
        m_ThreadId = threadId;
        m_Index = index;
        auto* laneTransform = world->GetComponent<se::ui::components::RectTransformComponent>(m_Entity);
        laneTransform->anchors = { 0.f, 1.f, 0.f, 0.f };
        laneTransform->minHeight = height;
        laneTransform->maxHeight = height;
        laneTransform->needsLayout = true;
        util::SetText(world, m_Label, name);
        util::SetImageColor(world, m_Entity, util::LaneBackgroundColor(index));
        util::SetImageColor(world, m_LabelBackground, util::LaneBackgroundColor(index));
        Hide();
    }

    void ProfilerThreadLane::SetHeight(const float height)
    {
        auto* world = Application::Get()->GetWorld();
        if (auto* transform = world->GetComponent<se::ui::components::RectTransformComponent>(m_Entity))
        {
            transform->minHeight = height;
            transform->maxHeight = height;
        }
    }

    void ProfilerThreadLane::Hide()
    {
        auto* world = Application::Get()->GetWorld();
        for (const auto& entity : { m_Entity, m_LabelBackground, m_Label, m_ResizeHandle, m_EventResizeHandle })
        {
            util::SetWidgetVisibility(world, entity, se::ui::Visibility::Collapsed);
        }
    }

    void ProfilerThreadLane::ClearEventSlots()
    {
        HideEventSlotsFrom(0);
    }

    std::span<const ProfilerThreadLane::EventWidgetSlot> ProfilerThreadLane::BindEvents(
        const std::span<const profiling::ProfileEvent> events,
        const std::span<const size_t> indices)
    {
        auto* world = Application::Get()->GetWorld();
        if (indices.size() > m_EventSlots.size())
        {
            CreateEventSlots(indices.size() - m_EventSlots.size());
        }
        const auto boundCount = std::min(indices.size(), m_EventSlots.size());
        for (size_t slotIndex = 0; slotIndex < boundCount; ++slotIndex)
        {
            const auto& slot = m_EventSlots[slotIndex];
            const auto& event = events[indices[slotIndex]];
            const auto depth = event.depth;
            if (auto* barTransform = world->GetComponent<se::ui::components::RectTransformComponent>(slot.entity))
            {
                barTransform->needsLayout = false;
            }
            if (auto* labelTransform = world->GetComponent<se::ui::components::RectTransformComponent>(slot.label))
            {
                labelTransform->needsLayout = false;
            }
            util::SetImageColor(world, slot.entity, util::EventColor(depth));
            if (auto* eventLabel = world->GetComponent<se::ui::components::TextComponent>(slot.label))
            {
                const auto textColor = util::EventTextColor(depth);
                eventLabel->textColour = math::Vec3(textColor.red, textColor.green, textColor.blue);
            }
            util::SetText(world, slot.label, event.name);
            util::SetWidgetVisibility(world, slot.entity, se::ui::Visibility::Collapsed);
            util::SetWidgetVisibility(world, slot.label, se::ui::Visibility::Collapsed);
        }
        HideEventSlotsFrom(boundCount);
        return std::span<const EventWidgetSlot>(m_EventSlots).first(boundCount);
    }

    bool ProfilerThreadLane::Place(const int left,
                                   const int top,
                                   const int width,
                                   const int height,
                                   const se::ui::Rect& viewportRect,
                                   const se::ui::Rect& labelViewportRect,
                                   const int labelLayer,
                                   const double contentScale)
    {
        auto* world = Application::Get()->GetWorld();
        auto* laneTransform = world->GetComponent<se::ui::components::RectTransformComponent>(m_Entity);
        if (!laneTransform)
        {
            return false;
        }

        laneTransform->rect.topLeft = { left, top };
        laneTransform->rect.size = { width, height };
        laneTransform->desiredSize = {};
        laneTransform->cachedParentSize = {};
        const auto eventLaneRect = laneTransform->rect;
        const bool laneVisible = eventLaneRect.Intersects(viewportRect);
        util::SetWidgetVisibility(world, m_Entity, laneVisible
            ? se::ui::Visibility::Visible
            : se::ui::Visibility::Collapsed);

        const se::ui::Rect labelLaneRect{
            .topLeft = { labelViewportRect.topLeft.x, eventLaneRect.topLeft.y },
            .size = { labelViewportRect.size.x, eventLaneRect.size.y }
        };
        const bool labelLaneVisible = labelLaneRect.Intersects(labelViewportRect);
        if (auto* labelBackgroundTransform = world->GetComponent<se::ui::components::RectTransformComponent>(
                m_LabelBackground))
        {
            labelBackgroundTransform->layer = labelLayer;
            labelBackgroundTransform->rect = labelLaneRect;
            labelBackgroundTransform->needsLayout = false;
        }
        util::SetWidgetVisibility(world, m_LabelBackground, labelLaneVisible
            ? se::ui::Visibility::Visible
            : se::ui::Visibility::Collapsed);
        if (auto* labelTransform = world->GetComponent<se::ui::components::RectTransformComponent>(m_Label))
        {
            const auto horizontalPadding = static_cast<int>(8.f * contentScale);
            labelTransform->layer = labelLayer;
            labelTransform->rect.topLeft = { labelLaneRect.topLeft.x + horizontalPadding, labelLaneRect.topLeft.y };
            labelTransform->rect.size = { std::max(0, labelLaneRect.size.x - horizontalPadding * 2),
                                          labelLaneRect.size.y };
            labelTransform->needsLayout = false;
        }
        util::SetWidgetVisibility(world, m_Label, labelLaneVisible
            ? se::ui::Visibility::Visible
            : se::ui::Visibility::Collapsed);
        const auto handleHeight = util::GetLaneResizeHandleHeightPixels(contentScale);
        const auto labelHandleRect = util::ClipLaneResizeHandle(
            labelLaneRect, labelViewportRect, handleHeight);
        if (auto* handleTransform = world->GetComponent<se::ui::components::RectTransformComponent>(m_ResizeHandle))
        {
            handleTransform->layer = labelLayer;
            handleTransform->rect = labelHandleRect;
            handleTransform->needsLayout = false;
        }
        util::SetWidgetVisibility(world, m_ResizeHandle, labelHandleRect.size.x > 0 && labelHandleRect.size.y > 0
            ? se::ui::Visibility::Visible
            : se::ui::Visibility::Collapsed);

        const auto eventHandleRect = util::ClipLaneResizeHandle(
            eventLaneRect, viewportRect, handleHeight);
        if (auto* eventHandleTransform = world->GetComponent<se::ui::components::RectTransformComponent>(
                m_EventResizeHandle))
        {
            eventHandleTransform->layer = laneTransform->layer;
            eventHandleTransform->rect = eventHandleRect;
            eventHandleTransform->needsLayout = false;
        }
        util::SetWidgetVisibility(world, m_EventResizeHandle,
            eventHandleRect.size.x > 0 && eventHandleRect.size.y > 0
                ? se::ui::Visibility::Visible
                : se::ui::Visibility::Collapsed);
        return true;
    }

    bool ProfilerThreadLane::HasPendingLayout() const
    {
        auto* world = Application::Get()->GetWorld();
        return std::ranges::any_of(
            std::initializer_list<ecs::Id>{ m_Entity, m_LabelBackground, m_Label, m_ResizeHandle, m_EventResizeHandle },
            [world](const auto& entity)
            {
                const auto* transform = world->GetComponent<se::ui::components::RectTransformComponent>(entity);
                return transform && transform->needsLayout;
            });
    }

    void ProfilerThreadLane::CreateEventSlots(const size_t count)
    {
        auto* world = Application::Get()->GetWorld();
        const auto scene = Application::Get()->GetEditor()->GetEditorScene();
        const auto* parentTransform = world->GetComponent<se::ui::components::RectTransformComponent>(m_Entity);
        const auto layer = parentTransform ? parentTransform->layer : 0;
        const auto bars = world->CreateEntities<se::ui::components::RectTransformComponent,
                                                se::ui::components::WidgetComponent,
                                                se::ui::components::ImageComponent>(scene, "Profiler Event", count);
        const auto labels = world->CreateEntities<se::ui::components::RectTransformComponent,
                                                  se::ui::components::WidgetComponent,
                                                  se::ui::components::TextComponent>(scene, "Profiler Event Label", count);
        m_EventSlots.reserve(m_EventSlots.size() + count);
        for (size_t index = 0; index < std::min(bars.size(), labels.size()); ++index)
        {
            const EventWidgetSlot slot{ bars[index], labels[index] };
            auto* barTransform = world->GetComponent<se::ui::components::RectTransformComponent>(slot.entity);
            barTransform->anchors = { 0.f, 0.f, 0.f, 0.f };
            barTransform->layer = layer;
            barTransform->needsLayout = false;
            auto* barWidget = world->GetComponent<se::ui::components::WidgetComponent>(slot.entity);
            barWidget->visibility = se::ui::Visibility::Collapsed;
            auto* barImage = world->GetComponent<se::ui::components::ImageComponent>(slot.entity);
            barImage->materialInstance = util::CreateBarMaterial(util::EventColor(0));
            world->AddChild(m_Entity, slot.entity);

            auto* labelTransform = world->GetComponent<se::ui::components::RectTransformComponent>(slot.label);
            labelTransform->anchors = { 0.f, 1.f, 0.f, 1.f };
            labelTransform->layer = layer;
            labelTransform->minX = 2.f;
            labelTransform->maxX = 2.f;
            labelTransform->needsLayout = false;
            auto* labelWidget = world->GetComponent<se::ui::components::WidgetComponent>(slot.label);
            labelWidget->visibility = se::ui::Visibility::Collapsed;
            auto* eventLabel = world->GetComponent<se::ui::components::TextComponent>(slot.label);
            eventLabel->font = "/engine_assets/fonts/CascadiaCode.sass";
            eventLabel->fontSize = EventLabelFontSize;
            eventLabel->wrap = se::ui::text::WrapMode::None;
            eventLabel->alignment = se::ui::text::Alignment::Center;
            const auto textColor = util::EventTextColor(0);
            eventLabel->textColour = math::Vec3(textColor.red, textColor.green, textColor.blue);
            world->AddChild(slot.entity, slot.label);
            m_EventSlots.push_back(slot);
        }
    }

    void ProfilerThreadLane::HideEventSlotsFrom(const size_t first)
    {
        auto* world = Application::Get()->GetWorld();
        for (size_t slotIndex = first; slotIndex < m_EventSlots.size(); ++slotIndex)
        {
            const auto& slot = m_EventSlots[slotIndex];
            util::SetWidgetVisibility(world, slot.entity, se::ui::Visibility::Collapsed);
            util::SetWidgetVisibility(world, slot.label, se::ui::Visibility::Collapsed);
            util::SetText(world, slot.label, "");
        }
    }
}
