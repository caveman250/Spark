#include "ToolbarWindow.h"

#include <filesystem>

#include "editor/Editor.h"
#include "editor/ui/profiler/util/ProfilerWidgetUtil.h"
#include "engine/Application.h"
#include "engine/render/MaterialInstance.h"
#include "engine/ui/components/ButtonComponent.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/ui/components/MouseInputComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/TextComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/util/ComboBoxUtil.h"
#include "platform/IWindow.h"

namespace se::editor::ui
{
    static constexpr float ToolbarMargin = 6.f;
    static constexpr float TextButtonWidth = 50.f;
    static constexpr float TextButtonInset = 6.f;
    static constexpr float ComboBoxInset = 7.f;
    static constexpr float IconButtonWidth = 32.f;
    static constexpr float IconButtonIconSize = 12.f;
    static constexpr float IconButtonOffset = 4.f;
    static constexpr float PlayerCountOffset = 58.f;
    static constexpr float PlayerCountWidth = 110.f;
    static constexpr float IconSize = 18.f;
    static constexpr float IconInset = (ToolbarWindow::Height - IconSize) / 2.f;
    static constexpr float IconSpacing = 10.f;
    static constexpr float TitleCharacterWidth = 8.5f;
    static constexpr int ToolbarFontSize = 14;

    static ecs::Id CreateToolbarButton(const ecs::Id& parent,
                                       const std::string& name,
                                       const float anchor,
                                       const float minX,
                                       const float maxX,
                                       const float inset,
                                       const std::function<void()>& onClick)
    {
        auto* world = Application::Get()->GetWorld();
        const ecs::Id entity = world->CreateEntity(Application::Get()->GetEditor()->GetEditorScene(), name);
        auto* rect = world->AddComponent<se::ui::components::RectTransformComponent>(entity);
        rect->anchors = { .left = anchor, .right = anchor, .top = 0.f, .bottom = 0.f };
        rect->minX = minX;
        rect->maxX = maxX;
        rect->minY = inset;
        rect->maxY = ToolbarWindow::Height - inset;
        world->AddComponent<se::ui::components::WidgetComponent>(entity);
        world->AddComponent<se::ui::components::ButtonComponent>(entity)->onReleased.Subscribe([onClick](const input::MouseButton button, bool)
        {
            if (button == input::MouseButton::Left)
            {
                onClick();
            }
        });
        world->AddChild(parent, entity);
        return entity;
    }

    static void SetButtonImages(const ecs::Id& entity,
                                const std::string& image,
                                const std::string& hoveredImage,
                                const std::string& pressedImage)
    {
        auto* button = Application::Get()->GetWorld()->GetComponent<se::ui::components::ButtonComponent>(entity);
        button->image = std::format("/engine_assets/textures/{}.sass", image);
        button->hoveredImage = std::format("/engine_assets/textures/{}.sass", hoveredImage);
        button->pressedImage = std::format("/engine_assets/textures/{}.sass", pressedImage);
    }

    static void SetButtonImages(const ecs::Id& entity, const std::string& image)
    {
        SetButtonImages(entity, image, image + "_hovered", image + "_pressed");
    }

    static void SetGizmoButtonImages(const ecs::Id& entity, const std::string& image, const bool active)
    {
        const std::string activeImage = image + "_active";
        SetButtonImages(entity, active ? activeImage : image, active ? activeImage : image + "_hovered", activeImage);
    }

    static ecs::Id CreateTextButton(const ecs::Id& parent,
                                    const std::string& label,
                                    const float anchor,
                                    const float minX,
                                    const float maxX,
                                    const std::function<void()>& onClick)
    {
        const ecs::Id button = CreateToolbarButton(parent, label + " Button", anchor, minX, maxX, TextButtonInset, onClick);
        SetButtonImages(button, "editor_button");

        auto* world = Application::Get()->GetWorld();
        const ecs::Id textEntity = world->CreateEntity(Application::Get()->GetEditor()->GetEditorScene(), label + " Text");
        auto* text = world->AddComponent<se::ui::components::TextComponent>(textEntity);
        text->font = "/engine_assets/fonts/CascadiaCode.sass";
        text->fontSize = ToolbarFontSize;
        text->text = label;
        text->alignment = se::ui::text::Alignment::Center;
        auto* rect = world->AddComponent<se::ui::components::RectTransformComponent>(textEntity);
        rect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        rect->minY = 3;
        world->AddComponent<se::ui::components::WidgetComponent>(textEntity);
        world->AddChild(button, textEntity);
        return button;
    }

    static void CreateIconButton(const ecs::Id& parent,
                                    const std::string& name,
                                    const float anchor,
                                    const float minX,
                                    const float maxX,
                                    ecs::Id& icon,
                                    const std::function<void()>& onClick)
    {
        const ecs::Id button = CreateToolbarButton(parent, name, anchor, minX, maxX, TextButtonInset, onClick);
        SetButtonImages(button, "editor_button");

        auto* world = Application::Get()->GetWorld();
        icon = world->CreateEntity(Application::Get()->GetEditor()->GetEditorScene(), name + " Icon");
        auto* rect = world->AddComponent<se::ui::components::RectTransformComponent>(icon);
        rect->anchors = { .left = 0.5f, .right = 0.5f, .top = 0.5f, .bottom = 0.5f };
        rect->minX = rect->minY = -IconButtonIconSize / 2.f;
        rect->maxX = rect->maxY = IconButtonIconSize / 2.f;
        world->AddComponent<se::ui::components::WidgetComponent>(icon);
        world->AddComponent<se::ui::components::ImageComponent>(icon)->materialInstance =
            std::make_shared<render::MaterialInstance>("/engine_assets/materials/ui_alpha_texture.sass");
        world->AddChild(button, icon);
    }

    static void SetIcon(const ecs::Id& entity, const std::string& image)
    {
        const asset::AssetReference<asset::Texture> texture = std::format("/engine_assets/textures/{}.sass", image);
        Application::Get()->GetWorld()->GetComponent<se::ui::components::ImageComponent>(entity)->materialInstance->SetUniform("Texture", 1, &texture);
    }

    static void SetVisible(const ecs::Id& entity, const bool visible)
    {
        if (entity != ecs::InvalidEntity)
        {
            profiler::util::SetWidgetVisibility(Application::Get()->GetWorld(),
                                                entity,
                                                visible ? se::ui::Visibility::Visible : se::ui::Visibility::Collapsed);
        }
    }

    static void SetHorizontalOffsets(const ecs::Id& entity, const float minX, const float width)
    {
        auto* rect = Application::Get()->GetWorld()->GetComponent<se::ui::components::RectTransformComponent>(entity);
        rect->minX = minX;
        rect->maxX = minX + width;
    }

    static bool IsOverControl(const ecs::Id& entity, const math::IntVec2& position)
    {
        auto* world = Application::Get()->GetWorld();
        return std::ranges::any_of(world->GetChildren(entity), [world, &position](const ecs::Id& child)
        {
            const auto* rect = world->GetComponent<se::ui::components::RectTransformComponent>(child);
            return rect && rect->rect.Contains(position) &&
                (world->HasComponent<se::ui::components::MouseInputComponent>(child) || IsOverControl(child, position));
        });
    }

    void ToolbarWindow::ConstructUI()
    {
        auto* world = Application::Get()->GetWorld();

        m_Window = world->CreateEntity(m_Editor->GetEditorScene(), "Toolbar");
        auto* rect = world->AddComponent<se::ui::components::RectTransformComponent>(m_Window);
        rect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 0.f };
        rect->maxY = Height;
        world->AddComponent<se::ui::components::WidgetComponent>(m_Window);
        world->AddComponent<se::ui::components::MouseInputComponent>(m_Window);
        world->AddComponent<se::ui::components::ImageComponent>(m_Window)->materialInstance =
            std::make_shared<render::MaterialInstance>("/engine_assets/materials/editor_title_bar_bg.sass");

        m_ExitButton = CreateTextButton(m_Window, "Exit", 0.f, ToolbarMargin, ToolbarMargin + TextButtonWidth, [this]
        {
            m_Editor->GetModeManager().RequestExit();
        });
        CreateTitle();
        m_TranslateButton = CreateToolbarButton(m_Window, "Translate Button", 0.f, 0.f, IconSize, IconInset, [this]
        {
            m_PendingAction = [this] { m_Editor->GetGizmoManager().SetGizmoType(GizmoType::Translate); };
        });
        m_RotateButton = CreateToolbarButton(m_Window, "Rotate Button", 0.f, 0.f, IconSize, IconInset, [this]
        {
            m_PendingAction = [this] { m_Editor->GetGizmoManager().SetGizmoType(GizmoType::Rotate); };
        });
        CreatePlayControls();
        if (Application::HasNetworking())
        {
            CreatePlayerCountBox();
        }

        auto* window = Application::Get()->GetWindow();
        window->EnableCustomTitleBar([toolbar = m_Window](const int x, const int y)
        {
            const auto* toolbarRect = Application::Get()->GetWorld()->GetComponent<se::ui::components::RectTransformComponent>(toolbar);
            return toolbarRect && toolbarRect->rect.Contains(math::IntVec2(x, y)) && !IsOverControl(toolbar, { x, y });
        });
        if (window->NeedsTitleBarButtons())
        {
            CreateWindowButtons();
        }

        m_State = GetState();
        ApplyState(*m_State);
    }

    void ToolbarWindow::DestroyUI()
    {
        Application::Get()->GetWorld()->DestroyEntity(m_Window);
        m_Window = ecs::InvalidEntity;
        m_State.reset();
    }

    void ToolbarWindow::Update()
    {
        if (const auto action = std::exchange(m_PendingAction, {}))
        {
            action();
        }

        if (auto state = GetState(); state != m_State)
        {
            ApplyState(state);
            m_State = std::move(state);
        }
    }

    void ToolbarWindow::CreateTitle()
    {
        auto* world = Application::Get()->GetWorld();
        m_Title = world->CreateEntity(m_Editor->GetEditorScene(), "Toolbar Title");
        auto* text = world->AddComponent<se::ui::components::TextComponent>(m_Title);
        text->font = "/engine_assets/fonts/CascadiaCode.sass";
        text->fontSize = ToolbarFontSize;
        text->wrap = se::ui::text::WrapMode::Crop;
        auto* rect = world->AddComponent<se::ui::components::RectTransformComponent>(m_Title);
        rect->anchors = { .left = 0.f, .right = 0.f, .top = 0.f, .bottom = 1.f };
        rect->minY = 9;
        world->AddComponent<se::ui::components::WidgetComponent>(m_Title);
        world->AddChild(m_Window, m_Title);
    }

    void ToolbarWindow::CreatePlayControls()
    {
        auto* world = Application::Get()->GetWorld();
        m_PlayControls = world->CreateEntity(m_Editor->GetEditorScene(), "Play Controls");
        auto* rect = world->AddComponent<se::ui::components::RectTransformComponent>(m_PlayControls);
        rect->anchors = { .left = 0.5f, .right = 0.5f, .top = 0.f, .bottom = 0.f };
        rect->maxY = Height;
        world->AddComponent<se::ui::components::WidgetComponent>(m_PlayControls);
        world->AddChild(m_Window, m_PlayControls);

        CreateIconButton(m_PlayControls, "Play Button", 0.5f, -(IconButtonOffset + IconButtonWidth), -IconButtonOffset, m_PlayIcon, [this]
        {
            m_PendingAction = [this] { m_Editor->GetModeManager().GetMode().OnPlayPressed(); };
        });
        CreateIconButton(m_PlayControls, "Pause Button", 0.5f, IconButtonOffset, IconButtonOffset + IconButtonWidth, m_PauseIcon, [this]
        {
            m_PendingAction = [this] { m_Editor->GetModeManager().GetMode().OnPausePressed(); };
        });
    }

    void ToolbarWindow::CreatePlayerCountBox()
    {
        se::ui::util::ComboBoxParams players = {
            .fontSize = ToolbarFontSize,
            .onItemSelected = [editor = m_Editor](const int index) { editor->SetPlayerCount(index + 1); },
            .selectedIndex = m_Editor->GetPlayerCount() - 1,
            .scene = m_Editor->GetEditorScene(),
            .minHeight = Height - ComboBoxInset * 2.f
        };
        for (int count = 1; count <= Editor::MaxPlayers; ++count)
        {
            players.options.push_back(count == 1 ? "1 Player" : std::format("{} Players", count));
        }

        const auto combo = se::ui::util::CreateComboBox(players);
        combo.rectTransform->anchors = { .left = 0.5f, .right = 0.5f, .top = 0.f, .bottom = 0.f };
        combo.rectTransform->minY = ComboBoxInset;
        combo.rectTransform->maxY = Height - ComboBoxInset;
        Application::Get()->GetWorld()->AddChild(m_Window, combo.id);
        m_PlayerCountBox = combo.id;
    }

    void ToolbarWindow::CreateWindowButtons()
    {
        auto* window = Application::Get()->GetWindow();
        const std::pair<std::string, std::function<void()>> buttons[] =
        {
            { "editor_close", [window] { window->OnClose(); } },
            { "editor_maximise", [window] { window->ToggleMaximised(); } },
            { "editor_minimise", [window] { window->Minimise(); } }
        };

        float right = ToolbarMargin;
        for (const auto& [image, onClick] : buttons)
        {
            ecs::Id icon = ecs::InvalidEntity;
            CreateIconButton(m_Window, image, 1.f, right + IconButtonWidth, right, icon, [this, onClick]
            {
                m_PendingAction = onClick;
            });
            SetIcon(icon, image);
            right += IconButtonWidth + IconButtonOffset;
        }
    }

    ToolbarWindow::State ToolbarWindow::GetState() const
    {
        const auto& modeManager = m_Editor->GetModeManager();
        const auto& mode = modeManager.GetMode();
        const auto asset = mode.GetEditingAsset();

        State state = {
            .title = std::filesystem::path(m_Editor->GetScenePath()).stem().string(),
            .inset = Application::Get()->GetWindow()->GetTitleBarInset(),
            .editingAsset = modeManager.IsEditingAsset(),
            .showGizmos = !modeManager.IsEditingAsset() || modeManager.IsEditingPrefab(),
            .showPlayControls = mode.HasPlayControls(),
            .inGameMode = m_Editor->InGameMode(),
            .paused = mode.IsPaused(),
            .gizmoType = m_Editor->GetGizmoManager().GetGizmoType()
        };
        if (asset)
        {
            state.title += (state.title.empty() ? "" : " > ") + asset->GetName();
        }
        return state;
    }

    void ToolbarWindow::ApplyState(const State& state) const
    {
        auto* world = Application::Get()->GetWorld();

        SetVisible(m_ExitButton, state.editingAsset);
        SetVisible(m_TranslateButton, state.showGizmos);
        SetVisible(m_RotateButton, state.showGizmos);
        SetVisible(m_PlayControls, state.showPlayControls);
        SetVisible(m_PlayerCountBox, !state.editingAsset);

        constexpr float playControlsExtent = IconButtonOffset + IconButtonWidth;
        const bool showPlayerCount = m_PlayerCountBox != ecs::InvalidEntity && !state.editingAsset;
        const float centreOffset = showPlayerCount ? (playControlsExtent - PlayerCountOffset - PlayerCountWidth) / 2.f : 0.f;
        SetHorizontalOffsets(m_PlayControls, centreOffset - playControlsExtent, playControlsExtent * 2.f);
        if (m_PlayerCountBox != ecs::InvalidEntity)
        {
            SetHorizontalOffsets(m_PlayerCountBox, centreOffset + PlayerCountOffset, PlayerCountWidth);
        }

        SetIcon(m_PlayIcon, state.inGameMode && !state.editingAsset ? "editor_stop" : "editor_play");
        SetIcon(m_PauseIcon, state.paused ? "editor_pause_active" : "editor_pause");
        SetGizmoButtonImages(m_TranslateButton, "editor_translate", state.gizmoType == GizmoType::Translate);
        SetGizmoButtonImages(m_RotateButton, "editor_rotate", state.gizmoType == GizmoType::Rotate);

        profiler::util::SetText(world, m_Title, state.title);
        const float left = state.inset + ToolbarMargin;
        SetHorizontalOffsets(m_ExitButton, left, TextButtonWidth);
        const float titleX = state.editingAsset ? left + TextButtonWidth + ToolbarMargin : left;
        const float titleWidth = static_cast<float>(state.title.size()) * TitleCharacterWidth;
        const float gizmoX = titleX + titleWidth + IconSpacing;
        SetHorizontalOffsets(m_Title, titleX, titleWidth);
        SetHorizontalOffsets(m_TranslateButton, gizmoX, IconSize);
        SetHorizontalOffsets(m_RotateButton, gizmoX + IconSize + IconSpacing, IconSize);
        world->GetComponent<se::ui::components::RectTransformComponent>(m_Window)->needsLayout = true;
    }
}
