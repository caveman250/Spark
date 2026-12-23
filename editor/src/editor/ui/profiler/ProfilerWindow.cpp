#include "ProfilerWindow.h"

#include <format>
#include <functional>

#include "engine/Application.h"
#include "engine/input/InputComponent.h"
#include "engine/render/MaterialInstance.h"
#include "engine/ui/components/ButtonComponent.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/ui/components/KeyInputComponent.h"
#include "engine/ui/components/MouseInputComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/TextComponent.h"
#include "engine/ui/components/TitleBarComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/util/WindowUtil.h"

namespace se::editor::ui::profiler
{
    namespace
    {
        constexpr int CaptureDelayFrames = 5;

        ecs::Id CreateButton(ecs::World* world,
                             const ecs::Id& scene,
                             const ecs::Id& parent,
                             const std::string& text,
                             const float x,
                             const float width,
                             std::function<void()> onClick)
        {
            const auto entity = world->CreateEntity(scene, text);
            auto* transform = world->AddComponent<se::ui::components::RectTransformComponent>(entity);
            transform->anchors = { 0.f, 0.f, 0.f, 0.f };
            transform->minX = x;
            transform->maxX = x + width;
            transform->minY = 3.f;
            transform->maxY = 27.f;
            world->AddComponent<se::ui::components::WidgetComponent>(entity);

            world->AddComponent<se::ui::components::ImageComponent>(entity);
            auto* button = world->AddComponent<se::ui::components::ButtonComponent>(entity);
            button->image = "/engine_assets/textures/editor_button.sass";
            button->hoveredImage = "/engine_assets/textures/editor_button_pressed.sass";
            button->pressedImage = "/engine_assets/textures/editor_button_hovered.sass";
            button->onReleased.Subscribe([onClick = std::move(onClick)](input::MouseButton, bool)
            {
                onClick();
            });

            const auto labelEntity = world->CreateEntity(scene, text + " Label");
            auto* labelTransform = world->AddComponent<se::ui::components::RectTransformComponent>(labelEntity);
            labelTransform->anchors = { 0.f, 1.f, 0.f, 1.f };
            labelTransform->needsLayout = true;
            labelTransform->minY = 6;
            world->AddComponent<se::ui::components::WidgetComponent>(labelEntity);
            auto* label = world->AddComponent<se::ui::components::TextComponent>(labelEntity);
            label->font = "/engine_assets/fonts/CascadiaCode.sass";
            label->fontSize = 14;
            label->text = text;
            label->alignment = se::ui::text::Alignment::Center;
            label->wrap = se::ui::text::WrapMode::Crop;
            label->textColour = { 0.8f, 0.8f, 0.8f };
            world->AddChild(entity, labelEntity);
            world->AddChild(parent, entity);
            return entity;
        }
    }

    void ProfilerWindow::ConstructUI()
    {
        m_FramesUntilCapture.reset();
        m_LastHoverPosition.reset();
        m_GraphDirty = true;
        auto& profiler = profiling::Profiler::Get();
        m_WasRecording = profiler.IsRecording();
        m_HasCachedSnapshot = !m_WasRecording;
        m_CapturedSnapshot = m_HasCachedSnapshot ? profiler.GetSnapshot() : profiling::ProfilerSnapshot{};
        m_Timeline = std::make_unique<ProfilerTimeline>(m_CapturedSnapshot);
        m_FrameBar = std::make_unique<ProfilerFrameBar>(m_CapturedSnapshot);

        auto* world = Application::Get()->GetWorld();
        const auto scene = Application::Get()->GetEditor()->GetEditorScene();

        m_InputBlocker = world->CreateEntity(scene, "Profiler Input Blocker");
        world->AddComponent<se::ui::components::WidgetComponent>(m_InputBlocker);
        auto* mouseInput = world->AddComponent<se::ui::components::MouseInputComponent>(m_InputBlocker);
        mouseInput->buttonMask = 0xFFFFFFFF;
        auto* keyInput = world->AddComponent<se::ui::components::KeyInputComponent>(m_InputBlocker);
        keyInput->keyMask = input::Key::Unknown;
        auto* blockerTransform = world->AddComponent<se::ui::components::RectTransformComponent>(m_InputBlocker);
        blockerTransform->anchors = { 0.f, 1.f, 0.f, 1.f };
        blockerTransform->layer = -999;
        blockerTransform->needsLayout = true;
        auto* blockerImage = world->AddComponent<se::ui::components::ImageComponent>(m_InputBlocker);
        blockerImage->materialInstance = std::make_shared<render::MaterialInstance>("/engine_assets/materials/editor_inputblocker.sass");

        se::ui::components::RectTransformComponent* windowTransform;
        se::ui::components::WindowComponent* windowComponent;
        se::ui::components::TitleBarComponent* titleBarComponent;
        ecs::Id contentArea;
        ecs::Id titleArea;
        const auto window = se::ui::util::CreateWindow(&windowTransform,
                                                    &windowComponent,
                                                    &titleBarComponent,
                                                    contentArea,
                                                    titleArea,
                                                    "Profiler",
                                                    scene);
        world->RenameEntity(window, "Profiler Window");
        windowTransform->anchors = { 0.08f, 0.92f, 0.06f, 0.94f };
        world->AddChild(m_InputBlocker, window);

        m_Timeline->ConstructUI(m_InputBlocker, contentArea);
        m_FrameBar->ConstructUI(contentArea);

        CreateButton(world, scene, contentArea, "Start Profiling", 4.f, 132.f, [this]
        {
            RequestCapture();
        });
        CreateButton(world, scene, contentArea, "Stop Profiling", 140.f, 132.f, [this]
        {
            if (m_FramesUntilCapture)
            {
                // Recording hasn't started yet, so cancel and show the previous capture again.
                m_FramesUntilCapture.reset();
                m_HasCachedSnapshot = false;
                m_GraphDirty = true;
                return;
            }
            profiling::Profiler::Get().StopCapture();
        });

        // Last, so it is drawn over everything else.
        m_Tooltip = se::ui::util::CreateTooltip(scene, m_InputBlocker);
    }

    void ProfilerWindow::Update()
    {
        ToolWindow::Update();

        auto& profiler = profiling::Profiler::Get();
        if (m_FramesUntilCapture && (*m_FramesUntilCapture)-- == 0)
        {
            m_FramesUntilCapture.reset();
            m_HasCachedSnapshot = false;
            profiler.StartCapture();
            m_WasRecording = true;
        }
        const bool recording = profiler.IsRecording();
        if (recording != m_WasRecording)
        {
            m_LastHoverPosition.reset();
        }
        // Before the timeline input, so a jump is picked up as a scroll change this frame.
        if (const auto clickedFrame = m_FrameBar->Update(recording))
        {
            m_Timeline->JumpToFrame(m_CapturedSnapshot.frames[*clickedFrame]);
        }
        m_Timeline->UpdateInput(recording);
        if (recording)
        {
            if (!m_WasRecording)
            {
                m_Timeline->ResetLaneHeights();
                ClearGraph();
            }
        }
        else
        {
            if (m_WasRecording || !m_HasCachedSnapshot)
            {
                m_CapturedSnapshot = profiler.GetSnapshot();
                m_HasCachedSnapshot = true;
                if (m_WasRecording)
                {
                    m_Timeline->ResetZoom();
                    m_GraphDirty = true;
                }
            }
            if (m_CapturedSnapshot.completed)
            {
                if (m_GraphDirty)
                {
                    m_GraphDirty = false;
                    m_FrameBar->Clear();
                    m_Timeline->Rebuild();
                    UpdateTooltip(recording);
                    // The new bars have no positions until next frame, so look again then.
                    m_LastHoverPosition.reset();
                    m_WasRecording = recording;
                    return;
                }
                m_Timeline->UpdateGeometry();
            }
        }

        UpdateTooltip(recording);
        m_WasRecording = recording;
    }

    void ProfilerWindow::UpdateTooltip(const bool recording)
    {
        const bool timelineChanged = m_Timeline->ConsumeHoverChange();
        const bool frameBarChanged = m_FrameBar->ConsumeHoverChange();
        if (recording)
        {
            se::ui::util::HideTooltip(m_Tooltip);
            return;
        }

        auto* world = Application::Get()->GetWorld();
        const auto* input = world->GetSingletonComponent<input::InputComponent>();
        const math::IntVec2 mousePosition(input->mouseX, input->mouseY);
        if (!timelineChanged && !frameBarChanged && m_LastHoverPosition == mousePosition)
        {
            return;
        }
        m_LastHoverPosition = mousePosition;

        auto item = m_FrameBar->GetHoveredItem();
        if (!item)
        {
            item = m_Timeline->GetEventAt(mousePosition);
        }
        if (!item)
        {
            se::ui::util::HideTooltip(m_Tooltip);
            return;
        }
        se::ui::util::ShowTooltip(m_Tooltip,
            std::format("{}\n{:.3f} ms", item->name, static_cast<double>(item->durationNanoseconds) / 1000000.0),
            mousePosition);
    }

    void ProfilerWindow::RequestCapture()
    {
        if (m_FramesUntilCapture || profiling::Profiler::Get().IsRecording())
        {
            return;
        }

        m_Timeline->ResetZoom();
        m_GraphDirty = true;
        // An empty snapshot marked as cached, so the previous capture isn't rebuilt while waiting.
        m_CapturedSnapshot = {};
        m_HasCachedSnapshot = true;
        m_Timeline->ResetLaneHeights();
        ClearGraph();
        m_Timeline->DestroyLanes();
        m_FrameBar->DestroyBars();
        m_FramesUntilCapture = CaptureDelayFrames;
    }

    void ProfilerWindow::ClearGraph()
    {
        m_Timeline->Clear();
        m_FrameBar->Clear();
        se::ui::util::HideTooltip(m_Tooltip);
    }

    void ProfilerWindow::DestroyUI()
    {
        m_Timeline.reset();
        m_FrameBar.reset();
        if (m_InputBlocker != ecs::InvalidEntity)
        {
            Application::Get()->GetWorld()->DestroyEntity(m_InputBlocker);
            m_InputBlocker = ecs::InvalidEntity;
        }
        m_Tooltip = {};
        m_CapturedSnapshot = {};
        m_HasCachedSnapshot = false;
        m_FramesUntilCapture.reset();
    }
}
