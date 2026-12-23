#include "ProfilerThreadLanes.h"

#include <algorithm>
#include <iterator>

#include "EventRange.h"
#include "engine/Application.h"
#include "engine/input/InputComponent.h"
#include "engine/ui/components/MouseInputComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "platform/IWindow.h"
#include "platform/MouseCursorUtil.h"
#include "util/EventProjectionUtil.h"
#include "util/LaneUtil.h"

namespace se::editor::ui::profiler
{
    ProfilerThreadLanes::~ProfilerThreadLanes()
    {
        ResetResize();
    }

    void ProfilerThreadLanes::ConstructUI(const ecs::Id& root,
                                          const ecs::Id& graphContent,
                                          const ecs::Id& labelViewport)
    {
        auto* world = Application::Get()->GetWorld();
        const auto scene = Application::Get()->GetEditor()->GetEditorScene();
        m_GraphContent = graphContent;
        m_LabelViewport = labelViewport;

        m_Pool = world->CreateEntity(scene, "Profiler Widget Pool");
        auto* poolTransform = world->AddComponent<se::ui::components::RectTransformComponent>(m_Pool);
        poolTransform->anchors = { 0.f, 0.f, 0.f, 0.f };
        auto* poolWidget = world->AddComponent<se::ui::components::WidgetComponent>(m_Pool);
        poolWidget->visibility = se::ui::Visibility::Collapsed;
        world->AddChild(root, m_Pool);
    }

    void ProfilerThreadLanes::Build(const profiling::ProfilerSnapshot& snapshot)
    {
        auto threads = snapshot.threads;
        std::ranges::sort(threads, [](const auto& lhs, const auto& rhs)
        {
            return lhs.id < rhs.id;
        });

        std::unordered_map<uint64_t, size_t> threadDepths;
        for (const auto& event : snapshot.events)
        {
            const auto fullRange = util::TimestampsToEventRange(
                event.startNanoseconds, event.endNanoseconds, snapshot.durationNanoseconds);
            if (fullRange.end <= fullRange.start)
            {
                continue;
            }

            threadDepths[event.threadId] = std::max(threadDepths[event.threadId], event.depth);
        }

        for (size_t threadIndex = 0; threadIndex < threads.size(); ++threadIndex)
        {
            const auto& thread = threads[threadIndex];
            const auto depthIt = threadDepths.find(thread.id);
            const auto maxDepth = depthIt != threadDepths.end() ? depthIt->second : 0;
            const auto defaultHeight = util::DefaultLaneHeight(maxDepth, ProfilerThreadLane::BarHeight);
            auto& height = m_Heights.try_emplace(thread.id, defaultHeight).first->second;
            height = util::ClampLaneHeight(height);

            auto reusable = std::ranges::find(m_InactiveLanes, thread.id, &ProfilerThreadLane::GetThreadId);
            if (reusable == m_InactiveLanes.end() && !m_InactiveLanes.empty())
            {
                reusable = std::prev(m_InactiveLanes.end());
            }
            ProfilerThreadLane lane;
            if (reusable != m_InactiveLanes.end())
            {
                lane = std::move(*reusable);
                m_InactiveLanes.erase(reusable);
                lane.Attach(m_Pool, m_GraphContent, m_LabelViewport);
            }
            else
            {
                lane.Create(m_GraphContent, m_LabelViewport, threadIndex);
            }
            lane.Assign(thread.id, threadIndex, thread.name, height);
            m_Lanes.emplace(thread.id, std::move(lane));
        }
    }

    void ProfilerThreadLanes::Clear()
    {
        for (auto& [threadId, lane] : m_Lanes)
        {
            static_cast<void>(threadId);
            lane.Detach(m_Pool, m_GraphContent, m_LabelViewport);
            m_InactiveLanes.push_back(std::move(lane));
        }
        m_Lanes.clear();
        for (auto& lane : m_InactiveLanes)
        {
            lane.Hide();
            lane.ClearEventSlots();
        }
        ResetResize();
    }

    void ProfilerThreadLanes::DestroyInactive()
    {
        for (auto& lane : m_InactiveLanes)
        {
            lane.Destroy();
        }
        m_InactiveLanes.clear();
    }

    void ProfilerThreadLanes::ResetHeights()
    {
        m_Heights.clear();
    }

    void ProfilerThreadLanes::Hide()
    {
        for (auto& [threadId, lane] : m_Lanes)
        {
            static_cast<void>(threadId);
            lane.Hide();
        }
    }

    bool ProfilerThreadLanes::UpdateResize(const bool recording)
    {
        auto* world = Application::Get()->GetWorld();
        const auto* inputComp = world->GetSingletonComponent<input::InputComponent>();
        bool resized = false;
        const auto leftButton = static_cast<size_t>(input::MouseButton::Left);
        const bool leftDown = leftButton < inputComp->mouseButtonStates.size() &&
                              inputComp->mouseButtonStates[leftButton] == input::KeyState::Down;
        bool hoveringResizeHandle = false;
        if (!recording)
        {
            for (const auto& [threadId, lane] : m_Lanes)
            {
                for (const auto& handle : { lane.GetResizeHandle(), lane.GetEventResizeHandle() })
                {
                    if (handle == ecs::InvalidEntity)
                    {
                        continue;
                    }
                    const auto* mouseInput = world->GetComponent<se::ui::components::MouseInputComponent>(handle);
                    if (!mouseInput)
                    {
                        continue;
                    }
                    hoveringResizeHandle = hoveringResizeHandle || mouseInput->hovered;
                    const auto pressed = std::ranges::any_of(mouseInput->mouseEvents, [](const auto& event)
                    {
                        return event.button == input::MouseButton::Left && event.state == input::KeyState::Down;
                    });
                    if (!m_IsResizingLane && pressed)
                    {
                        m_IsResizingLane = true;
                        m_ResizingThreadId = threadId;
                        m_ResizeStartMouseY = inputComp->mouseY;
                        m_ResizeStartHeight = m_Heights[threadId];
                    }
                }
            }
        }

        if (m_IsResizingLane)
        {
            if (leftDown)
            {
                const auto contentScale = Application::Get()->GetWindow()->GetContentScale();
                const auto mouseDeltaPixels = static_cast<int64_t>(inputComp->mouseY) - m_ResizeStartMouseY;
                const auto height = util::LaneHeightFromMouseDelta(
                    m_ResizeStartHeight, mouseDeltaPixels, contentScale);
                auto& currentHeight = m_Heights[m_ResizingThreadId];
                if (height != currentHeight)
                {
                    currentHeight = height;
                    if (auto* lane = Find(m_ResizingThreadId))
                    {
                        lane->SetHeight(height);
                    }
                    resized = true;
                }
            }
            else
            {
                m_IsResizingLane = false;
            }
        }

        const auto showResizeCursor = !recording && (m_IsResizingLane || hoveringResizeHandle);
        if (showResizeCursor != m_IsShowingResizeCursor)
        {
            MouseCursorUtil::SetMouseCursor(showResizeCursor ? MouseCursor::ResizeUpDown : MouseCursor::Arrow);
            m_IsShowingResizeCursor = showResizeCursor;
        }
        return resized;
    }

    int ProfilerThreadLanes::Place(const int left,
                                   const int top,
                                   const int width,
                                   const se::ui::Rect& viewportRect,
                                   const int spacing,
                                   const double contentScale)
    {
        auto* world = Application::Get()->GetWorld();
        const auto* labelViewportTransform = world->GetComponent<se::ui::components::RectTransformComponent>(m_LabelViewport);
        const auto labelViewportRect = labelViewportTransform ? labelViewportTransform->rect : se::ui::Rect{};
        const auto labelLayer = labelViewportTransform ? labelViewportTransform->layer : 0;

        std::vector<ProfilerThreadLane*> ordered;
        ordered.reserve(m_Lanes.size());
        for (auto& [threadId, lane] : m_Lanes)
        {
            static_cast<void>(threadId);
            ordered.push_back(&lane);
        }
        std::ranges::sort(ordered, {}, &ProfilerThreadLane::GetIndex);

        auto laneTop = top;
        for (auto* lane : ordered)
        {
            const auto stored = GetHeight(lane->GetThreadId());
            const auto height = stored ? static_cast<int>(util::ClampLaneHeight(*stored) * contentScale) : 0;
            if (lane->Place(left, laneTop, width, height, viewportRect, labelViewportRect, labelLayer, contentScale))
            {
                laneTop += height + spacing;
            }
        }
        return laneTop;
    }

    bool ProfilerThreadLanes::HasPendingLayout() const
    {
        return std::ranges::any_of(m_Lanes, [](const auto& entry)
        {
            return entry.second.HasPendingLayout();
        });
    }

    ProfilerThreadLane* ProfilerThreadLanes::Find(const uint64_t threadId)
    {
        const auto found = m_Lanes.find(threadId);
        return found == m_Lanes.end() ? nullptr : &found->second;
    }

    std::optional<float> ProfilerThreadLanes::GetHeight(const uint64_t threadId) const
    {
        const auto found = m_Heights.find(threadId);
        return found == m_Heights.end() ? std::nullopt : std::optional(found->second);
    }

    void ProfilerThreadLanes::ResetResize()
    {
        m_IsResizingLane = false;
        if (m_IsShowingResizeCursor)
        {
            MouseCursorUtil::SetMouseCursor(MouseCursor::Arrow);
            m_IsShowingResizeCursor = false;
        }
    }
}
