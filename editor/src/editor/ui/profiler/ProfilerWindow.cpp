#include "ProfilerWindow.h"

#include "RemoteCaptureSource.h"

#include <chrono>
#include <format>
#include <functional>

#include "editor/Editor.h"
#include "engine/Application.h"
#include "engine/input/InputComponent.h"
#include "engine/profiling/CaptureFile.h"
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
        constexpr float StatusLineHeight = 22.f;
        constexpr float ToolbarHeight = 32.f;

        ecs::Id CreateButton(ecs::World* world,
                             const ecs::Id& scene,
                             const ecs::Id& parent,
                             const std::string& text,
                             const float x,
                             const float y,
                             const float width,
                             std::function<void()> onClick)
        {
            const auto entity = world->CreateEntity(scene, text);
            auto* transform = world->AddComponent<se::ui::components::RectTransformComponent>(entity);
            transform->anchors = { 0.f, 0.f, 0.f, 0.f };
            transform->minX = x;
            transform->maxX = x + width;
            transform->minY = y + 3.f;
            transform->maxY = y + 27.f;
            world->AddComponent<se::ui::components::WidgetComponent>(entity);

            world->AddComponent<se::ui::components::ImageComponent>(entity);
            auto* button = world->AddComponent<se::ui::components::ButtonComponent>(entity);
            button->image = "/engine_assets/textures/editor_panel_button.sass";
            button->hoveredImage = "/engine_assets/textures/editor_panel_button_hovered.sass";
            button->pressedImage = "/engine_assets/textures/editor_button_pressed.sass";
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

    ProfilerWindow::ProfilerWindow(Editor* editor, const bool standalone)
        : ToolWindow(editor), m_Standalone(standalone)
    {
        if (standalone)
        {
            m_Source = std::make_unique<RemoteCaptureSource>();
        }
        else
        {
            m_Source = std::make_unique<LocalCaptureSource>();
        }
    }

    void ProfilerWindow::ConstructUI()
    {
        m_FramesUntilCapture.reset();
        m_LastHoverPosition.reset();
        m_GraphDirty = true;
        m_WasRecording = m_Source->IsRecording();
        m_HasCachedSnapshot = !m_WasRecording;
        m_CapturedSnapshot = m_HasCachedSnapshot ? m_Source->GetSnapshot() : profiling::ProfilerSnapshot{};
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
        std::function<void()> closeCallback = {};
        if (!m_Standalone)
        {
            closeCallback = [editor = m_Editor] { editor->CloseProfiler(); };
        }
        const auto window = se::ui::util::CreateWindow(&windowTransform,
                                                    &windowComponent,
                                                    &titleBarComponent,
                                                    contentArea,
                                                    titleArea,
                                                    "Profiler",
                                                    scene,
                                                    closeCallback);
        world->RenameEntity(window, "Profiler Window");
        if (m_Standalone)
        {
            windowTransform->anchors = { 0.f, 1.f, 0.f, 1.f };
        }
        else
        {
            windowTransform->anchors = { 0.08f, 0.92f, 0.06f, 0.94f };
        }
        world->AddChild(m_InputBlocker, window);

        m_Timeline->ConstructUI(m_InputBlocker, contentArea, StatusLineHeight + ToolbarHeight);
        m_FrameBar->ConstructUI(contentArea);

        m_StatusText = world->CreateEntity(scene, "Profiler Status");
        auto* statusTransform = world->AddComponent<se::ui::components::RectTransformComponent>(m_StatusText);
        statusTransform->anchors = { 0.f, 1.f, 0.f, 0.f };
        statusTransform->minX = 6.f;
        statusTransform->maxX = 6.f;
        statusTransform->minY = 6.f;
        statusTransform->maxY = StatusLineHeight;
        world->AddComponent<se::ui::components::WidgetComponent>(m_StatusText);
        auto* status = world->AddComponent<se::ui::components::TextComponent>(m_StatusText);
        status->font = "/engine_assets/fonts/CascadiaCode.sass";
        status->fontSize = 14;
        status->wrap = se::ui::text::WrapMode::Crop;
        status->textColour = { 0.8f, 0.8f, 0.8f };
        world->AddChild(contentArea, m_StatusText);

        m_LoadButton = CreateButton(world, scene, contentArea, "Load Profile", 4.f, StatusLineHeight, 132.f, [this]
        {
            RequestFileDialog(NativeFileDialogMode::Open);
        });
        m_SaveButton = CreateButton(world, scene, contentArea, "Save Profile", 140.f, StatusLineHeight, 132.f, [this]
        {
            RequestFileDialog(NativeFileDialogMode::Save);
        });

        const auto startButton = CreateButton(world, scene, contentArea, "Start Profiling", 276.f, StatusLineHeight, 132.f, [this]
        {
            RequestCapture();
        });
        const auto stopButton = CreateButton(world, scene, contentArea, "Stop Profiling", 412.f, StatusLineHeight, 132.f, [this]
        {
            if (m_FramesUntilCapture)
            {
                // Recording hasn't started yet, so cancel and show the previous capture again.
                m_FramesUntilCapture.reset();
                m_HasCachedSnapshot = false;
                m_GraphDirty = true;
                return;
            }
            m_Source->Stop();
        });
        m_CaptureButtons = { startButton, stopButton };
        UpdateToolbar();

        // Last, so it is drawn over everything else.
        m_Tooltip = se::ui::util::CreateTooltip(scene, m_InputBlocker);
    }

    void ProfilerWindow::Update()
    {
        ToolWindow::Update();

        UpdateFileDialog();
        UpdateToolbar();
        if (m_FramesUntilCapture && !m_Source->IsConnected())
        {
            m_FramesUntilCapture.reset();
            m_HasCachedSnapshot = false;
            m_GraphDirty = true;
        }
        if (m_PendingLoad && m_FramesUntilLoad-- == 0)
        {
            m_CapturedSnapshot = std::move(*m_PendingLoad);
            m_PendingLoad.reset();
            m_GraphDirty = true;
        }
        if (m_FramesUntilCapture && (*m_FramesUntilCapture)-- == 0)
        {
            m_FramesUntilCapture.reset();
            m_HasCachedSnapshot = false;
            m_Source->Start();
            m_WasRecording = true;
        }
        const bool recording = m_Source->IsRecording();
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
            m_PendingLoad.reset();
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
                m_CapturedSnapshot = m_Source->GetSnapshot();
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
        if (m_FramesUntilCapture || !m_Source->IsConnected() || m_Source->IsRecording())
        {
            return;
        }

        ResetGraph();
        m_FileMessage.clear();
        m_PendingLoad.reset();
        m_CapturedSnapshot = {};
        m_HasCachedSnapshot = true;
        m_FramesUntilCapture = CaptureDelayFrames;
    }

    void ProfilerWindow::ResetGraph()
    {
        m_Timeline->ResetZoom();
        m_GraphDirty = true;
        m_LastHoverPosition.reset();
        m_Timeline->ResetLaneHeights();
        ClearGraph();
        m_Timeline->DestroyLanes();
        m_FrameBar->DestroyBars();
    }

    void ProfilerWindow::RequestFileDialog(const NativeFileDialogMode mode)
    {
        const bool save = mode == NativeFileDialogMode::Save;
        m_FileDialog.Show(mode, {
            .title = save ? "Save Profile" : "Load Profile",
            .typeName = "Profile",
            .extension = profiling::CaptureFileExtension,
            .defaultName = std::format("capture.{}", profiling::CaptureFileExtension)
        });
    }

    void ProfilerWindow::UpdateFileDialog()
    {
        const auto chosen = m_FileDialog.Poll();
        if (!chosen)
        {
            return;
        }
        const auto& path = chosen->path;
        const bool recording = m_FramesUntilCapture || m_Source->IsRecording();

        if (chosen->mode == NativeFileDialogMode::Save)
        {
            const bool saved = !recording && m_CapturedSnapshot.completed &&
                profiling::SaveCaptureFile(path, m_CapturedSnapshot);
            m_FileMessage = std::format("{} {}", saved ? "Saved" : "Couldn't save", path);
            return;
        }

        auto loaded = recording ? std::nullopt : profiling::LoadCaptureFile(path);
        if (!loaded)
        {
            m_FileMessage = std::format("Couldn't load {}", path);
            return;
        }

        ResetGraph();
        m_CapturedSnapshot = {};
        m_HasCachedSnapshot = true;
        m_PendingLoad = std::move(*loaded);
        m_FramesUntilLoad = CaptureDelayFrames;
        m_FileMessage = std::format("Loaded {}", path);
    }

    void ProfilerWindow::UpdateToolbar()
    {
        auto* world = Application::Get()->GetWorld();
        const auto setVisible = [world](const ecs::Id& button, const bool visible)
        {
            const auto visibility = visible ? se::ui::Visibility::Visible : se::ui::Visibility::Collapsed;
            auto* widget = world->GetComponent<se::ui::components::WidgetComponent>(button);
            if (widget && widget->visibility != visibility)
            {
                widget->visibility = visibility;
                widget->dirty = true;
                if (auto* parentTransform = world->GetComponent<se::ui::components::RectTransformComponent>(world->GetParent(button)))
                {
                    parentTransform->needsLayout = true;
                }
            }
        };

        for (const auto& button : m_CaptureButtons)
        {
            setVisible(button, m_Source->IsConnected());
        }

        const bool idle = !m_FramesUntilCapture && !m_Source->IsRecording();
        setVisible(m_LoadButton, idle);
        setVisible(m_SaveButton, idle && m_CapturedSnapshot.completed);

        if (auto* status = world->GetComponent<se::ui::components::TextComponent>(m_StatusText))
        {
            const auto connection = m_Source->GetStatus();
            const auto separator = connection.empty() || m_FileMessage.empty() ? "" : " | ";
            status->text = connection + separator + m_FileMessage;
        }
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
        m_CaptureButtons.clear();
        m_StatusText = ecs::InvalidEntity;
        m_LoadButton = ecs::InvalidEntity;
        m_SaveButton = ecs::InvalidEntity;
        m_FileDialog = {};
        m_PendingLoad.reset();
        m_FileMessage.clear();
        m_CapturedSnapshot = {};
        m_HasCachedSnapshot = false;
        m_FramesUntilCapture.reset();
    }
}
