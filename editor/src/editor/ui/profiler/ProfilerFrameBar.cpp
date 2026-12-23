#include "ProfilerFrameBar.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <utility>

#include "components/ProfilerGraphComponent.h"
#include "engine/Application.h"
#include "engine/input/InputComponent.h"
#include "engine/render/MaterialInstance.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/ui/components/MouseInputComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/ScrollBoxComponent.h"
#include "engine/ui/components/ScrollViewComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/util/ScrollViewMath.h"
#include "platform/IWindow.h"
#include "util/ProfilerWidgetUtil.h"

namespace se::editor::ui::profiler
{
    namespace
    {
        constexpr float FrameBarWidth = 5.f;
        constexpr float FrameBarSpacing = 1.f;
        constexpr uint64_t SlowFrameNanoseconds = 16'660'000;
        constexpr uint64_t VerySlowFrameNanoseconds = 33'330'000;
        constexpr util::Color FrameBarBackgroundColor{ 0.16f, 0.16f, 0.16f };
        constexpr util::Color FastFrameColor{ 0.25f, 0.72f, 0.31f };
        constexpr util::Color SlowFrameColor{ 0.95f, 0.57f, 0.1f };
        constexpr util::Color VerySlowFrameColor{ 0.86f, 0.22f, 0.2f };
        constexpr util::Color HoveredFrameBarColor{ 0.85f, 0.9f, 1.f };

        uint64_t GetFrameDuration(const profiling::ProfileFrame& frame)
        {
            return frame.endNanoseconds > frame.startNanoseconds
                ? frame.endNanoseconds - frame.startNanoseconds
                : 0;
        }

        util::Color GetFrameColor(const uint64_t durationNanoseconds)
        {
            if (durationNanoseconds < SlowFrameNanoseconds)
            {
                return FastFrameColor;
            }
            return durationNanoseconds < VerySlowFrameNanoseconds ? SlowFrameColor : VerySlowFrameColor;
        }
    }

    void ProfilerFrameBar::ConstructUI(const ecs::Id& parent)
    {
        auto* world = Application::Get()->GetWorld();
        const auto scene = Application::Get()->GetEditor()->GetEditorScene();
        const auto setStripTransform = [](se::ui::components::RectTransformComponent& transform,
                                          const float height,
                                          const float bottom)
        {
            transform.anchors = { 0.f, 1.f, 1.f, 1.f };
            transform.minX = AreaMargin;
            transform.maxX = AreaMargin;
            transform.minY = bottom + height;
            transform.maxY = bottom;
        };

        const auto scrollBox = se::ui::util::CreateScrollBox(scene, false, true);
        m_FrameBarScrollBox = scrollBox.scrollBoxEntity;
        m_FrameBarScrollView = scrollBox.scrollViewEntity;
        world->RenameEntity(m_FrameBarScrollBox, "Profiler Frame Times");
        setStripTransform(*scrollBox.transform,
                          AreaHeight + se::ui::util::ScrollBarGutterSize,
                          AreaMargin);
        auto* background = world->AddComponent<se::ui::components::ImageComponent>(m_FrameBarScrollBox);
        background->materialInstance = util::CreateBarMaterial(FrameBarBackgroundColor);
        world->AddChild(parent, m_FrameBarScrollBox);

        m_FrameBarContent = world->CreateEntity(scene, "Profiler Frame Times Content");
        auto* content = world->AddComponent<components::ProfilerGraphComponent>(m_FrameBarContent);
        content->paddingBottom = 0.f;
        world->AddComponent<se::ui::components::WidgetComponent>(m_FrameBarContent);
        auto* contentTransform = world->AddComponent<se::ui::components::RectTransformComponent>(m_FrameBarContent);
        contentTransform->anchors = { 0.f, 0.f, 0.f, 0.f };
        world->AddChild(m_FrameBarScrollView, m_FrameBarContent);

        m_FrameBarViewport = world->CreateEntity(scene, "Profiler Frame Bars");
        setStripTransform(*world->AddComponent<se::ui::components::RectTransformComponent>(m_FrameBarViewport),
                          AreaHeight,
                          AreaMargin + se::ui::util::ScrollBarGutterSize);
        world->AddComponent<se::ui::components::ScrollBoxComponent>(m_FrameBarViewport);
        world->AddComponent<se::ui::components::WidgetComponent>(m_FrameBarViewport);
        world->AddComponent<se::ui::components::MouseInputComponent>(m_FrameBarViewport);
        world->AddChild(parent, m_FrameBarViewport);
    }

    std::optional<size_t> ProfilerFrameBar::Update(const bool recording)
    {
        auto* world = Application::Get()->GetWorld();
        const auto* viewportTransform = world->GetComponent<se::ui::components::RectTransformComponent>(m_FrameBarViewport);
        const auto* mouseInput = world->GetComponent<se::ui::components::MouseInputComponent>(m_FrameBarViewport);
        const auto* scrollInput = world->GetComponent<se::ui::components::MouseInputComponent>(m_FrameBarScrollView);
        auto* scrollView = world->GetComponent<se::ui::components::ScrollViewComponent>(m_FrameBarScrollView);
        auto* content = world->GetComponent<components::ProfilerGraphComponent>(m_FrameBarContent);
        auto* contentTransform = world->GetComponent<se::ui::components::RectTransformComponent>(m_FrameBarContent);
        if (!viewportTransform || !mouseInput || !scrollInput || !scrollView || !content || !contentTransform)
        {
            return std::nullopt;
        }

        const auto& frames = m_Snapshot.frames;
        const auto frameCount = !recording && m_Snapshot.completed ? frames.size() : 0;
        if (frameCount != m_FrameBarContentFrameCount)
        {
            m_FrameBarContentFrameCount = frameCount;
            m_LongestFrameNanoseconds = 1;
            for (const auto& frame : frames)
            {
                m_LongestFrameNanoseconds = std::max(m_LongestFrameNanoseconds, GetFrameDuration(frame));
            }
            content->desiredWidth = static_cast<float>(frameCount) * (FrameBarWidth + FrameBarSpacing);
            contentTransform->desiredSize = {};
            contentTransform->cachedParentSize = {};
            contentTransform->needsLayout = true;
            if (auto* transform = world->GetComponent<se::ui::components::RectTransformComponent>(m_FrameBarScrollView))
            {
                transform->needsLayout = true;
            }
        }

        const auto area = viewportTransform->rect;
        const auto contentScale = Application::Get()->GetWindow()->GetContentScale();
        const auto barWidth = std::max(1, static_cast<int>(std::lround(FrameBarWidth * contentScale)));
        const auto slotWidth = barWidth + std::max(1, static_cast<int>(std::lround(FrameBarSpacing * contentScale)));
        const auto contentWidth = static_cast<int64_t>(frameCount) * slotWidth;
        const auto scrollRange = std::max<int64_t>(0, contentWidth - area.size.x);
        auto offset = static_cast<int64_t>(std::llround(
            std::clamp(scrollView->horizontalScrollAmount, 0.0, 1.0) * static_cast<double>(scrollRange)));

        if (scrollInput->hovered && scrollRange > 0)
        {
            for (const auto& event : scrollInput->mouseEvents)
            {
                if (se::ui::util::GetDominantWheelAxis(event) == se::ui::util::ScrollAxis::Vertical)
                {
                    offset = std::clamp<int64_t>(offset + event.scrollDelta, 0, scrollRange);
                    scrollView->horizontalScrollAmount = static_cast<double>(offset) / static_cast<double>(scrollRange);
                    m_HoverChanged = true;
                }
            }
        }

        contentTransform->rect.topLeft.x = area.topLeft.x - static_cast<int>(offset);

        const auto* inputComp = world->GetSingletonComponent<input::InputComponent>();
        std::optional<size_t> hovered;
        if (mouseInput->hovered && area.Contains(math::IntVec2(inputComp->mouseX, inputComp->mouseY)))
        {
            const auto index = (offset + std::max(0, inputComp->mouseX - area.topLeft.x)) / slotWidth;
            if (index < static_cast<int64_t>(frameCount))
            {
                hovered = static_cast<size_t>(index);
            }
        }
        if (hovered != m_HoveredFrame)
        {
            m_HoveredFrame = hovered;
            m_HoverChanged = true;
        }

        const auto firstFrame = static_cast<size_t>(offset / slotWidth);
        const auto visibleCount = frameCount > 0 && area.size.x > 0
            ? std::min(frameCount - firstFrame, static_cast<size_t>(area.size.x / slotWidth) + 2)
            : 0;
        const auto scene = Application::Get()->GetEditor()->GetEditorScene();
        if (visibleCount > m_FrameBars.size())
        {
            const auto entities = world->CreateEntities<se::ui::components::RectTransformComponent,
                                                        se::ui::components::WidgetComponent,
                                                        se::ui::components::ImageComponent>(
                scene, "Profiler Frame Bar", visibleCount - m_FrameBars.size());
            for (const auto& entity : entities)
            {
                auto* transform = world->GetComponent<se::ui::components::RectTransformComponent>(entity);
                transform->anchors = { 0.f, 0.f, 0.f, 0.f };
                auto* image = world->GetComponent<se::ui::components::ImageComponent>(entity);
                image->materialInstance = util::CreateBarMaterial(FastFrameColor);
                world->AddChild(m_FrameBarViewport, entity);
                m_FrameBars.push_back({ .entity = entity });
            }
        }

        for (size_t index = 0; index < m_FrameBars.size(); ++index)
        {
            auto& bar = m_FrameBars[index];
            auto* transform = world->GetComponent<se::ui::components::RectTransformComponent>(bar.entity);
            if (index >= visibleCount || !transform)
            {
                util::SetWidgetVisibility(world, bar.entity, se::ui::Visibility::Collapsed);
                continue;
            }

            const auto frameIndex = firstFrame + index;
            const auto duration = GetFrameDuration(frames[frameIndex]);
            const auto height = std::max(1, static_cast<int>(
                static_cast<double>(duration) / static_cast<double>(m_LongestFrameNanoseconds) * area.size.y));
            transform->layer = viewportTransform->layer;
            transform->rect.topLeft = {
                area.topLeft.x + static_cast<int>(static_cast<int64_t>(frameIndex) * slotWidth - offset),
                area.topLeft.y + area.size.y - height
            };
            transform->rect.size = { barWidth, height };
            transform->needsLayout = false;

            const bool highlighted = m_HoveredFrame == frameIndex;
            if (bar.frameIndex != frameIndex || bar.highlighted != highlighted)
            {
                util::SetImageColor(world, bar.entity, highlighted ? HoveredFrameBarColor : GetFrameColor(duration));
                bar.frameIndex = frameIndex;
                bar.highlighted = highlighted;
            }
            util::SetWidgetVisibility(world, bar.entity, se::ui::Visibility::Visible);
        }

        const bool clicked = std::ranges::any_of(mouseInput->mouseEvents, [](const auto& event)
        {
            return event.button == input::MouseButton::Left && event.state == input::KeyState::Down;
        });
        return clicked ? m_HoveredFrame : std::nullopt;
    }

    void ProfilerFrameBar::Clear()
    {
        auto* world = Application::Get()->GetWorld();
        for (auto& bar : m_FrameBars)
        {
            bar.frameIndex.reset();
            util::SetWidgetVisibility(world, bar.entity, se::ui::Visibility::Collapsed);
        }
        if (auto* scrollView = world->GetComponent<se::ui::components::ScrollViewComponent>(m_FrameBarScrollView))
        {
            scrollView->horizontalScrollAmount = 0.0;
            scrollView->horizontalScrollRemainder = 0.0;
        }
        m_FrameBarContentFrameCount.reset();
        m_HoveredFrame.reset();
        m_HoverChanged = true;
    }

    void ProfilerFrameBar::DestroyBars()
    {
        auto* world = Application::Get()->GetWorld();
        for (const auto& bar : m_FrameBars)
        {
            world->DestroyEntity(bar.entity);
        }
        m_FrameBars.clear();
    }

    std::optional<HoveredItem> ProfilerFrameBar::GetHoveredItem() const
    {
        if (!m_HoveredFrame)
        {
            return std::nullopt;
        }
        const auto& frame = m_Snapshot.frames[*m_HoveredFrame];
        return HoveredItem{ std::format("Frame {}", frame.index), GetFrameDuration(frame) };
    }

    bool ProfilerFrameBar::ConsumeHoverChange()
    {
        return std::exchange(m_HoverChanged, false);
    }
}
