#include "ProfilerTimeline.h"
#include "util/LaneUtil.h"

#include <algorithm>
#include <cmath>
#include <ranges>
#include <span>

#include "ProfilerFrameBar.h"
#include "components/ProfilerGraphComponent.h"
#include "engine/Application.h"
#include "engine/input/InputComponent.h"
#include "engine/input/InputUtil.h"
#include "engine/string/util/StringUtil.h"
#include "engine/ui/components/MouseInputComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/ScrollBoxComponent.h"
#include "engine/ui/components/ScrollViewComponent.h"
#include "engine/ui/components/TextComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/util/ScrollBoxUtil.h"
#include "engine/ui/util/ScrollViewMath.h"
#include "platform/IWindow.h"
#include "util/EventProjectionUtil.h"
#include "util/FrameTimeUtil.h"
#include "util/ProfilerWidgetUtil.h"

namespace se::editor::ui::profiler
{
    namespace
    {
        constexpr float ThreadLabelWidth = 0.18f;
    }

    void ProfilerTimeline::ConstructUI(const ecs::Id& root, const ecs::Id& contentArea, const float top)
    {
        auto* world = Application::Get()->GetWorld();
        const auto scene = Application::Get()->GetEditor()->GetEditorScene();

        auto scrollBox = se::ui::util::CreateScrollBox(scene, true, true);
        scrollBox.transform->minY = top;
        scrollBox.transform->anchors.left = ThreadLabelWidth;
        scrollBox.transform->maxY = ProfilerFrameBar::ReservedHeight;
        m_ScrollView = scrollBox.scrollViewEntity;
        if (auto* scrollView = world->GetComponent<se::ui::components::ScrollViewComponent>(m_ScrollView))
        {
            scrollView->usesDominantWheelAxis = true;
            scrollView->horizontalScrollAmount = 0.0;
        }
        world->AddChild(contentArea, scrollBox.scrollBoxEntity);

        m_LabelViewport = world->CreateEntity(scene, "Profiler Thread Labels");
        auto* labelViewportTransform = world->AddComponent<se::ui::components::RectTransformComponent>(m_LabelViewport);
        labelViewportTransform->anchors = { 0.f, ThreadLabelWidth, 0.f, 1.f };
        labelViewportTransform->minY = top;
        labelViewportTransform->maxY = ProfilerFrameBar::ReservedHeight + se::ui::util::ScrollBarGutterSize;
        world->AddComponent<se::ui::components::ScrollBoxComponent>(m_LabelViewport);
        world->AddComponent<se::ui::components::WidgetComponent>(m_LabelViewport);
        world->AddChild(contentArea, m_LabelViewport);

        m_GraphContent = world->CreateEntity(scene, "Profiler Graph");
        world->AddComponent<components::ProfilerGraphComponent>(m_GraphContent);
        world->AddComponent<se::ui::components::WidgetComponent>(m_GraphContent);
        auto* graphTransform = world->AddComponent<se::ui::components::RectTransformComponent>(m_GraphContent);
        graphTransform->anchors = { 0.f, 0.f, 0.f, 0.f };
        world->AddChild(scrollBox.scrollViewEntity, m_GraphContent);
        m_Lanes.ConstructUI(root, m_GraphContent, m_LabelViewport);
    }

    void ProfilerTimeline::UpdateInput(const bool recording)
    {
        auto* world = Application::Get()->GetWorld();
        auto* inputComp = world->GetSingletonComponent<input::InputComponent>();
        const auto* scrollTransform = world->GetComponent<se::ui::components::RectTransformComponent>(m_ScrollView);
        const auto* scrollInput = world->GetComponent<se::ui::components::MouseInputComponent>(m_ScrollView);
        auto* scrollView = world->GetComponent<se::ui::components::ScrollViewComponent>(m_ScrollView);
        const auto oldZoom = m_Zoom;
        const auto viewportWidth = scrollTransform ? scrollTransform->rect.size.x : 0;
        const auto initialVisibleCaptureSpan = GetInitialVisibleSpan();
        const auto* graphTransform = world->GetComponent<se::ui::components::RectTransformComponent>(m_GraphContent);
        if (graphTransform && (!m_HasLastGraphRect ||
            graphTransform->rect.topLeft.x != m_LastGraphLeft ||
            graphTransform->rect.topLeft.y != m_LastGraphTop ||
            graphTransform->rect.size.x != m_LastGraphContentWidth ||
            graphTransform->rect.size.y != m_LastGraphContentHeight))
        {
            m_GraphGeometryDirty = true;
            m_HoverChanged = true;
        }
        if (scrollTransform && viewportWidth != m_LastGraphWidth)
        {
            m_LastGraphWidth = viewportWidth;
            m_Zoom = std::min(m_Zoom, util::GetMaximumGraphZoom(viewportWidth, initialVisibleCaptureSpan));
            m_GraphGeometryDirty = true;
        }
        if (scrollView && (!m_HasLastHorizontalScrollAmount ||
                           scrollView->horizontalScrollAmount != m_LastHorizontalScrollAmount))
        {
            m_LastHorizontalScrollAmount = scrollView->horizontalScrollAmount;
            m_HasLastHorizontalScrollAmount = true;
            m_GraphGeometryDirty = true;
            m_HoverChanged = true;
        }
        if (!recording && scrollTransform && scrollInput &&
            scrollInput->hovered && viewportWidth > 0)
        {
            for (const auto& event : scrollInput->mouseEvents)
            {
                if (input::InputUtil::IsCtrlDown(inputComp))
                {
                    const auto scrollDelta = se::ui::util::GetDominantWheelDelta(event);
                    if (scrollDelta != 0.f)
                    {
                        const auto graphWidth = util::GetGraphContentWidthPixels(
                            viewportWidth, m_Zoom, initialVisibleCaptureSpan);
                        const auto captureFraction = util::GetCaptureFractionAtPointer(
                            inputComp->mouseX - scrollTransform->rect.topLeft.x,
                            viewportWidth,
                            graphWidth,
                            scrollView ? scrollView->horizontalScrollAmount : 0.0);
                        m_Zoom = std::clamp(m_Zoom * std::exp(-scrollDelta * 0.004f), util::MinimumZoom,
                            util::GetMaximumGraphZoom(viewportWidth, initialVisibleCaptureSpan));
                        if (scrollView)
                        {
                            const auto zoomedGraphWidth = util::GetGraphContentWidthPixels(
                                viewportWidth, m_Zoom, initialVisibleCaptureSpan);
                            scrollView->horizontalScrollAmount = util::GetScrollAmountForPointerAnchor(
                                captureFraction,
                                static_cast<double>(inputComp->mouseX - scrollTransform->rect.topLeft.x),
                                viewportWidth,
                                zoomedGraphWidth);
                        }
                    }
                }
            }
        }
        if (m_Zoom != oldZoom)
        {
            m_GraphGeometryDirty = true;
            m_HoverChanged = true;
        }
        if (scrollInput && std::ranges::any_of(scrollInput->mouseEvents, [](const auto& event)
            {
                return event.scrollDelta != 0 || event.horizontalScrollDelta != 0.f;
            }))
        {
            m_HoverChanged = true;
        }

        if (m_Lanes.UpdateResize(recording))
        {
            m_GraphGeometryDirty = true;
            m_HoverChanged = true;
        }
    }

    void ProfilerTimeline::UpdateGeometry()
    {
        if (m_GraphGeometryDirty)
        {
            UpdateGraphGeometry(true);
            m_GraphGeometryDirty = false;
        }
    }

    void ProfilerTimeline::Rebuild()
    {
        Clear();
        m_GraphGeometryDirty = false;
        m_EventLabelsDirty = true;
        const auto initialDuration = util::GetDuration(m_Snapshot.frames);
        if (initialDuration == 0)
        {
            return;
        }
        m_InitialFrameDurationNanoseconds = initialDuration;
        m_EventIndex.Build(std::span<const profiling::ProfileEvent>(m_Snapshot.events),
                           m_Snapshot.durationNanoseconds);

        m_Lanes.Build(m_Snapshot);

        UpdateGraphGeometry(false);
        m_GraphGeometryDirty = true;
        m_HoverChanged = true;
    }

    void ProfilerTimeline::Clear()
    {
        if (m_GraphContent == ecs::InvalidEntity)
        {
            return;
        }

        auto* world = Application::Get()->GetWorld();
        m_Lanes.Clear();
        m_RenderedEvents.clear();
        m_VisibleEventIndices.clear();
        m_ActiveFrameBatches.reset();
        m_InitialFrameDurationNanoseconds = 0;
        m_EventIndex.Build(std::span<const profiling::ProfileEvent>{}, 0);
        m_GraphGeometryDirty = false;
        m_HasLastGraphRect = false;
        m_EventLabelsDirty = true;
        m_HoverChanged = true;

        if (auto* graphTransform = world->GetComponent<se::ui::components::RectTransformComponent>(m_GraphContent))
        {
            graphTransform->desiredSize = {};
            graphTransform->cachedParentSize = {};
            graphTransform->needsLayout = true;
        }
        if (auto* graph = world->GetComponent<components::ProfilerGraphComponent>(m_GraphContent))
        {
            const auto* scrollTransform = world->GetComponent<se::ui::components::RectTransformComponent>(m_ScrollView);
            const auto contentScale = Application::Get()->GetWindow()->GetContentScale();
            graph->desiredWidth = scrollTransform
                ? static_cast<float>(scrollTransform->rect.size.x) / contentScale
                : 0.f;
        }
        if (auto* scrollView = world->GetComponent<se::ui::components::ScrollViewComponent>(m_ScrollView))
        {
            scrollView->scrollAmount = 0.f;
            scrollView->horizontalScrollAmount = 0.0;
            scrollView->horizontalScrollRemainder = 0.0;
            m_LastHorizontalScrollAmount = 0.0;
            m_HasLastHorizontalScrollAmount = true;
        }
        if (auto* scrollTransform = world->GetComponent<se::ui::components::RectTransformComponent>(m_ScrollView))
        {
            scrollTransform->needsLayout = true;
        }
    }

    void ProfilerTimeline::ResetZoom()
    {
        m_Zoom = util::MinimumZoom;
    }

    void ProfilerTimeline::ResetLaneHeights()
    {
        m_Lanes.ResetHeights();
    }

    void ProfilerTimeline::DestroyLanes()
    {
        m_Lanes.DestroyInactive();
    }

    void ProfilerTimeline::JumpToFrame(const profiling::ProfileFrame& frame)
    {
        auto* world = Application::Get()->GetWorld();
        const auto* scrollTransform = world->GetComponent<se::ui::components::RectTransformComponent>(m_ScrollView);
        auto* scrollView = world->GetComponent<se::ui::components::ScrollViewComponent>(m_ScrollView);
        const auto duration = m_Snapshot.durationNanoseconds;
        if (!scrollTransform || !scrollView || duration == 0 || m_InitialFrameDurationNanoseconds == 0)
        {
            return;
        }

        const auto viewportWidth = scrollTransform->rect.size.x;
        const auto graphWidth = util::GetGraphContentWidthPixels(viewportWidth, m_Zoom, GetInitialVisibleSpan());
        const auto range = util::TimestampsToEventRange(frame.startNanoseconds, frame.endNanoseconds, duration);
        const auto frameWidth = (range.end - range.start) * graphWidth;
        const auto pointerOffset = std::max(0.0, (viewportWidth - frameWidth) * 0.5);
        scrollView->horizontalScrollAmount = util::GetScrollAmountForPointerAnchor(
            range.start, pointerOffset, viewportWidth, graphWidth);
        scrollView->horizontalScrollRemainder = 0.0;
    }

    std::optional<HoveredItem> ProfilerTimeline::GetEventAt(const math::IntVec2& mousePosition) const
    {
        auto* world = Application::Get()->GetWorld();
        const auto* scrollTransform = world->GetComponent<se::ui::components::RectTransformComponent>(m_ScrollView);
        if (!scrollTransform || !scrollTransform->rect.Contains(mousePosition))
        {
            return std::nullopt;
        }

        for (const auto index : m_VisibleEventIndices | std::views::reverse)
        {
            const auto& event = m_RenderedEvents[index];
            const auto* barTransform = world->GetComponent<se::ui::components::RectTransformComponent>(event.entity);
            if (!barTransform)
            {
                continue;
            }
            const auto& rect = barTransform->rect;
            if (mousePosition.x >= rect.topLeft.x && mousePosition.x < rect.topLeft.x + rect.size.x &&
                mousePosition.y >= rect.topLeft.y && mousePosition.y < rect.topLeft.y + rect.size.y)
            {
                return HoveredItem{ event.name, event.durationNanoseconds };
            }
        }
        return std::nullopt;
    }

    bool ProfilerTimeline::ConsumeHoverChange()
    {
        return std::exchange(m_HoverChanged, false);
    }

    double ProfilerTimeline::GetInitialVisibleSpan() const
    {
        return m_Snapshot.durationNanoseconds > 0
            ? static_cast<double>(m_InitialFrameDurationNanoseconds) / m_Snapshot.durationNanoseconds
            : 1.0;
    }

    bool ProfilerTimeline::LoadVisibleFrameBatches()
    {
        if (m_Snapshot.durationNanoseconds == 0 || m_InitialFrameDurationNanoseconds == 0)
        {
            return false;
        }
        auto* world = Application::Get()->GetWorld();
        const auto* scrollTransform = world->GetComponent<se::ui::components::RectTransformComponent>(m_ScrollView);
        const auto* scrollView = world->GetComponent<se::ui::components::ScrollViewComponent>(m_ScrollView);
        const auto viewportWidth = scrollTransform ? scrollTransform->rect.size.x : 0;
        const auto initialVisibleCaptureSpan = GetInitialVisibleSpan();
        const auto graphWidth = util::GetGraphContentWidthPixels(viewportWidth, m_Zoom, initialVisibleCaptureSpan);
        const auto visibleRange = util::GetVisibleCaptureRange(
            viewportWidth, graphWidth, scrollView ? scrollView->horizontalScrollAmount : 0.0);
        const auto frames = std::span<const profiling::ProfileFrame>(m_Snapshot.frames);
        const auto batches = util::GetVisibleFrameRange(
            frames, m_Snapshot.durationNanoseconds, visibleRange);
        if (batches == m_ActiveFrameBatches)
        {
            return false;
        }
        m_ActiveFrameBatches = batches;
        m_VisibleEventIndices.clear();
        m_RenderedEvents.clear();
        std::vector<size_t> eventIndices;
        if (batches)
        {
            const auto [start, end] = util::GetFrameTimeRange(frames, batches->first, batches->second);
            eventIndices = m_EventIndex.Query(start, end);
        }
        std::unordered_map<uint64_t, std::vector<size_t>> eventsByThread;
        for (const auto eventIndex : eventIndices)
        {
            eventsByThread[m_Snapshot.events[eventIndex].threadId].push_back(eventIndex);
        }
        for (auto& [threadId, lane] : m_Lanes)
        {
            const auto found = eventsByThread.find(threadId);
            const auto indices = found == eventsByThread.end()
                ? std::span<const size_t>{}
                : std::span<const size_t>(found->second);
            const auto slots = lane.BindEvents(m_Snapshot.events, indices);
            for (size_t slotIndex = 0; slotIndex < slots.size(); ++slotIndex)
            {
                const auto& slot = slots[slotIndex];
                const auto& event = m_Snapshot.events[indices[slotIndex]];
                m_RenderedEvents.push_back({
                    .entity = slot.entity,
                    .label = slot.label,
                    .name = event.name,
                    .durationNanoseconds = event.endNanoseconds - event.startNanoseconds,
                    .threadId = event.threadId,
                    .range = util::TimestampsToEventRange(
                        event.startNanoseconds, event.endNanoseconds, m_Snapshot.durationNanoseconds),
                    .depth = event.depth
                });
            }
        }
        m_EventLabelsDirty = true;
        m_HoverChanged = true;
        return true;
    }

    void ProfilerTimeline::UpdateGraphGeometry(const bool updateRectanglesDirectly)
    {
        auto* world = Application::Get()->GetWorld();
        const auto* scrollTransform = world->GetComponent<se::ui::components::RectTransformComponent>(m_ScrollView);
        const auto viewportWidth = scrollTransform ? scrollTransform->rect.size.x : 0;
        const auto graphWidth = util::GetGraphContentWidthPixels(viewportWidth, m_Zoom, GetInitialVisibleSpan());
        const auto contentScale = Application::Get()->GetWindow()->GetContentScale();
        const auto* graphTransform = world->GetComponent<se::ui::components::RectTransformComponent>(m_GraphContent);
        LoadVisibleFrameBatches();

        const bool placeDirectly = updateRectanglesDirectly && scrollTransform && graphTransform &&
                                   graphTransform->rect.size.x > 0 && !HasPendingLayout();

        if (auto* graph = world->GetComponent<components::ProfilerGraphComponent>(m_GraphContent))
        {
            graph->desiredWidth = static_cast<float>(graphWidth) / contentScale;
        }
        UpdateEventDepthVisibility(graphWidth);
        UpdateEventLabels(graphWidth, contentScale);

        if (placeDirectly)
        {
            PlaceGraph(graphWidth, contentScale);
        }
        else
        {
            RequestGraphLayout(graphWidth);
        }
    }

    bool ProfilerTimeline::HasPendingLayout() const
    {
        auto* world = Application::Get()->GetWorld();
        const auto isPending = [world](const ecs::Id& entity)
        {
            const auto* transform = world->GetComponent<se::ui::components::RectTransformComponent>(entity);
            return transform && transform->needsLayout;
        };
        return isPending(m_ScrollView) || isPending(m_GraphContent) || m_Lanes.HasPendingLayout() ||
               std::ranges::any_of(m_RenderedEvents, [&isPending](const auto& event)
               {
                   return isPending(event.entity) || isPending(event.label);
               });
    }

    void ProfilerTimeline::UpdateEventDepthVisibility(const int graphWidth)
    {
        for (auto& event : m_RenderedEvents)
        {
            const auto height = m_Lanes.GetHeight(event.threadId);
            if (!m_Lanes.Find(event.threadId) || !height)
            {
                event.visible = false;
                continue;
            }

            event.visible = graphWidth > 0 && event.range.end > event.range.start &&
                            util::IsEventDepthVisible(event.depth, *height, ProfilerThreadLane::BarHeight);
        }
    }

    void ProfilerTimeline::UpdateEventLabels(const int graphWidth, const double contentScale)
    {
        if (!m_EventLabelsDirty && graphWidth == m_LastLabelGraphWidth &&
            contentScale == m_LastLabelContentScale)
        {
            return;
        }
        auto* world = Application::Get()->GetWorld();
        const auto glyphWidth = static_cast<float>(ProfilerThreadLane::EventLabelFontSize) * contentScale * 0.75f;
        for (auto& event : m_RenderedEvents)
        {
            const auto projectedRange = util::GetVisualRange(event.range, graphWidth);
            const auto barWidth = static_cast<float>((projectedRange.end - projectedRange.start) * graphWidth);
            const auto label = se::string::util::FitTextToWidth(event.name, barWidth, glyphWidth, 4.f * contentScale);
            event.labelVisible = !label.empty();
            util::SetText(world, event.label, label);
        }
        m_LastLabelGraphWidth = graphWidth;
        m_LastLabelContentScale = contentScale;
        m_EventLabelsDirty = false;
    }

    void ProfilerTimeline::RequestGraphLayout(const int graphWidth)
    {
        auto* world = Application::Get()->GetWorld();
        auto* graphTransform = world->GetComponent<se::ui::components::RectTransformComponent>(m_GraphContent);
        m_VisibleEventIndices.clear();
        m_Lanes.Hide();
        for (auto& event : m_RenderedEvents)
        {
            auto* transform = world->GetComponent<se::ui::components::RectTransformComponent>(event.entity);
            if (transform)
            {
                const auto anchors = util::GetVisualRange(event.range, graphWidth);
                transform->anchors = {
                    static_cast<float>(anchors.start),
                    static_cast<float>(anchors.end),
                    0.f,
                    0.f
                };
                transform->minY = 4.f + static_cast<float>(event.depth) * ProfilerThreadLane::BarHeight;
                transform->maxY = transform->minY + ProfilerThreadLane::BarHeight - 2.f;
                transform->needsLayout = true;
            }
            event.visible = false;
            util::SetWidgetVisibility(world, event.entity, se::ui::Visibility::Collapsed);
            util::SetWidgetVisibility(world, event.label, se::ui::Visibility::Collapsed);
        }

        if (graphTransform)
        {
            graphTransform->desiredSize = {};
            graphTransform->cachedParentSize = {};
            graphTransform->needsLayout = true;
        }
        if (auto* scrollViewTransform = world->GetComponent<se::ui::components::RectTransformComponent>(m_ScrollView))
        {
            scrollViewTransform->needsLayout = true;
        }
        m_HasLastGraphRect = false;
    }

    void ProfilerTimeline::PlaceGraph(const int graphWidth, const double contentScale)
    {
        auto* world = Application::Get()->GetWorld();
        const auto viewportRect = world->GetComponent<se::ui::components::RectTransformComponent>(m_ScrollView)->rect;
        auto* graphTransform = world->GetComponent<se::ui::components::RectTransformComponent>(m_GraphContent);
        const auto* scrollView = world->GetComponent<se::ui::components::ScrollViewComponent>(m_ScrollView);
        const auto scrollAmount = scrollView ? std::clamp(scrollView->horizontalScrollAmount, 0.0, 1.0) : 0.0;
        const auto scrollRange = std::max(0, graphWidth - viewportRect.size.x);
        graphTransform->rect.topLeft.x = viewportRect.topLeft.x -
            static_cast<int>(std::lround(scrollAmount * scrollRange));
        graphTransform->rect.size.x = graphWidth;
        graphTransform->desiredSize = {};
        graphTransform->cachedParentSize = {};

        const auto* graph = world->GetComponent<components::ProfilerGraphComponent>(m_GraphContent);
        const auto spacing = graph ? static_cast<int>(graph->spacing) : 0;
        const auto paddingBottom = graph ? static_cast<int>(graph->paddingBottom * contentScale) : 0;
        const auto graphTop = graphTransform->rect.topLeft.y;
        const auto lanesBottom = m_Lanes.Place(graphTransform->rect.topLeft.x, graphTop, graphWidth,
                                               viewportRect, spacing, contentScale);
        graphTransform->rect.size.y = std::max(0, lanesBottom - graphTop + paddingBottom);
        PlaceEvents(graphWidth, viewportRect, contentScale);

        m_LastGraphLeft = graphTransform->rect.topLeft.x;
        m_LastGraphTop = graphTransform->rect.topLeft.y;
        m_LastGraphContentWidth = graphTransform->rect.size.x;
        m_LastGraphContentHeight = graphTransform->rect.size.y;
        m_HasLastGraphRect = true;
    }

    void ProfilerTimeline::PlaceEvents(const int graphWidth,
                                       const se::ui::Rect& viewportRect,
                                       const double contentScale)
    {
        auto* world = Application::Get()->GetWorld();
        const auto* graphTransform = world->GetComponent<se::ui::components::RectTransformComponent>(m_GraphContent);
        m_VisibleEventIndices.clear();
        for (size_t eventIndex = 0; eventIndex < m_RenderedEvents.size(); ++eventIndex)
        {
            auto& event = m_RenderedEvents[eventIndex];
            const auto* lane = m_Lanes.Find(event.threadId);
            if (!lane)
            {
                continue;
            }
            const auto* laneTransform = world->GetComponent<se::ui::components::RectTransformComponent>(lane->GetEntity());
            auto* eventTransform = world->GetComponent<se::ui::components::RectTransformComponent>(event.entity);
            auto* labelTransform = world->GetComponent<se::ui::components::RectTransformComponent>(event.label);
            auto* labelWidget = world->GetComponent<se::ui::components::WidgetComponent>(event.label);
            if (!laneTransform || !eventTransform)
            {
                continue;
            }

            const auto eventRect = util::ProjectEventRect(event.range,
                                                          graphTransform->rect.topLeft.x,
                                                          laneTransform->rect.topLeft.y,
                                                          graphWidth,
                                                          event.depth,
                                                          ProfilerThreadLane::BarHeight,
                                                          contentScale);
            eventTransform->rect = eventRect;
            event.visible = event.visible && eventRect.Intersects(viewportRect);
            util::SetWidgetVisibility(world, event.entity, event.visible
                ? se::ui::Visibility::Visible
                : se::ui::Visibility::Collapsed);
            if (event.visible)
            {
                m_VisibleEventIndices.push_back(eventIndex);
            }
            if (labelTransform && labelWidget)
            {
                const auto labelRect = util::CalcEventLabelRect(eventRect, contentScale);
                labelTransform->rect = labelRect;
                util::SetWidgetVisibility(world, event.label, event.visible && event.labelVisible && labelRect.size.x > 0
                    ? se::ui::Visibility::Visible
                    : se::ui::Visibility::Collapsed);
            }
        }
    }
}
