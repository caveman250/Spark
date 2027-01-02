#include "StatusBarWindow.h"

#include "editor/Editor.h"
#include "editor/ui/Style.h"
#include "editor/ui/profiler/util/ProfilerWidgetUtil.h"
#include "editor/ui/properties/util/PropertyUtil.h"
#include "editor/ui/util/AssetTypeUtil.h"
#include "engine/Application.h"
#include "engine/render/MaterialInstance.h"
#include "engine/string/util/StringUtil.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/TextComponent.h"
#include "engine/ui/components/WidgetComponent.h"

#include <filesystem>

namespace se::editor::ui
{
    static constexpr float StatusBarMargin = 12.f;
    static constexpr float TextY = 4.f;
    static constexpr float CharacterWidth = 6.3f;
    static constexpr float ItemCountWidth = 200.f;
    static constexpr float DotSize = 6.f;
    static constexpr float DotSpacing = 6.f;
    static constexpr float PlayStateSpacing = 14.f;

    static ecs::Id CreateStatusText(const ecs::Id& parent, const std::string& name, const math::Vec3& colour)
    {
        auto* world = Application::Get()->GetWorld();
        const ecs::Id entity = world->CreateEntity(Application::Get()->GetEditor()->GetEditorScene(), name);
        auto* text = world->AddComponent<se::ui::components::TextComponent>(entity);
        text->font = style::FontPath;
        text->fontSize = style::FontSizeSmall;
        text->textColour = colour;
        text->wrap = se::ui::text::WrapMode::Crop;
        auto* rect = world->AddComponent<se::ui::components::RectTransformComponent>(entity);
        rect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        rect->minX = StatusBarMargin;
        rect->maxX = ItemCountWidth + StatusBarMargin;
        rect->minY = TextY;
        world->AddComponent<se::ui::components::WidgetComponent>(entity);
        world->AddChild(parent, entity);
        return entity;
    }

    void StatusBarWindow::ConstructUI()
    {
        auto* world = Application::Get()->GetWorld();

        m_Window = world->CreateEntity(m_Editor->GetEditorScene(), "Status Bar");
        auto* rect = world->AddComponent<se::ui::components::RectTransformComponent>(m_Window);
        rect->anchors = { .left = 0.f, .right = 1.f, .top = 1.f, .bottom = 1.f };
        rect->minY = Height;
        world->AddComponent<se::ui::components::WidgetComponent>(m_Window);
        world->AddComponent<se::ui::components::ImageComponent>(m_Window)->materialInstance =
            std::make_shared<render::MaterialInstance>("/engine_assets/materials/editor_title_bar_bg.sass");

        const math::Vec4 dotColour = { style::PlayingColour.x, style::PlayingColour.y, style::PlayingColour.z, 1.f };
        const auto dotMaterial = std::make_shared<render::MaterialInstance>("/engine_assets/materials/editor_card.sass");
        dotMaterial->SetUniform("fill_color", 1, &dotColour);
        dotMaterial->SetUniform("border_color", 1, &dotColour);

        m_PlayDot = world->CreateEntity(m_Editor->GetEditorScene(), "Play Dot");
        auto* dotRect = world->AddComponent<se::ui::components::RectTransformComponent>(m_PlayDot);
        dotRect->anchors = { .left = 0.f, .right = 0.f, .top = 0.5f, .bottom = 0.5f };
        dotRect->minX = StatusBarMargin;
        dotRect->maxX = StatusBarMargin + DotSize;
        dotRect->minY = -DotSize / 2.f - 1.f;
        dotRect->maxY = DotSize / 2.f - 1.f;
        world->AddComponent<se::ui::components::WidgetComponent>(m_PlayDot);
        world->AddComponent<se::ui::components::ImageComponent>(m_PlayDot)->materialInstance = dotMaterial;
        world->AddChild(m_Window, m_PlayDot);

        m_PlayState = CreateStatusText(m_Window, "Play State", style::PlayingColour);
        world->GetComponent<se::ui::components::RectTransformComponent>(m_PlayState)->minX = StatusBarMargin + DotSize + DotSpacing;
        m_Message = CreateStatusText(m_Window, "Status Message", style::StatusColour);
        m_ItemCount = CreateStatusText(m_Window, "Item Count", style::StatusColour);
        world->GetComponent<se::ui::components::TextComponent>(m_ItemCount)->alignment = se::ui::text::Alignment::Right;
        auto* countRect = world->GetComponent<se::ui::components::RectTransformComponent>(m_ItemCount);
        countRect->anchors.left = 1.f;
        countRect->minX = ItemCountWidth;
        countRect->maxX = StatusBarMargin;

        m_State = GetState();
        ApplyState(*m_State);
    }

    void StatusBarWindow::DestroyUI()
    {
        Application::Get()->GetWorld()->DestroyEntity(m_Window);
        m_Window = ecs::InvalidEntity;
        m_State.reset();
    }

    void StatusBarWindow::Update()
    {
        if (auto state = GetState(); state != m_State)
        {
            ApplyState(state);
            m_State = std::move(state);
        }
    }

    StatusBarWindow::State StatusBarWindow::GetState() const
    {
        const auto& modeManager = m_Editor->GetModeManager();
        const bool editingAsset = modeManager.IsEditingAsset();
        const bool playing = m_Editor->InGameMode();

        State state = {};
        if (playing)
        {
            state.playState = Application::Get()->GetWorld()->Paused() ? "Paused" : "Playing";
        }

        if (editingAsset)
        {
            state.message = GetEditingMessage();
        }
        else
        {
            state.message = playing ? "Scene changes made now are discarded on stop" : GetSelectionMessage();
        }

        if (!editingAsset || modeManager.IsEditingPrefab())
        {
            const size_t count = m_Editor->GetOutlineWindow().GetItemCount();
            state.itemCount = std::format("{} outline {}", count, count == 1 ? "item" : "items");
        }
        return state;
    }

    std::string StatusBarWindow::GetSelectionMessage() const
    {
        const auto& entities = m_Editor->GetSelectedEntities();
        if (entities.size() > 1)
        {
            return std::format("{} entities selected", entities.size());
        }

        if (entities.size() == 1 && Application::Get()->GetWorld()->IsAlive(entities.front()))
        {
            return std::format("{} selected", *entities.front().name);
        }

        if (const auto& asset = m_Editor->GetSelectedAsset())
        {
            return std::format("{} selected", asset->GetName());
        }

        if (const auto* component = m_Editor->GetSelectedSingletonComponent())
        {
            const std::string typeName = component->GetReflectType()->GetTypeName(nullptr);
            return std::format("{} selected", properties::util::GetComponentDisplayName(std::string_view(typeName).substr(typeName.rfind(':') + 1)));
        }

        return "Nothing selected";
    }

    std::string StatusBarWindow::GetEditingMessage() const
    {
        const auto& mode = m_Editor->GetModeManager().GetMode();
        const auto asset = mode.GetEditingAsset();
        const std::string shader = mode.GetOpenShader();
        if (!shader.empty() && shader != asset->m_Path)
        {
            return std::format("Editing shader {} in {}", std::filesystem::path(shader).stem().string(), asset->GetName());
        }
        return std::format("Editing {} {}", string::util::ToLower(util::GetAssetTypeInfo(asset->GetReflectType()).name), asset->GetName());
    }

    void StatusBarWindow::ApplyState(const State& state) const
    {
        auto* world = Application::Get()->GetWorld();
        profiler::util::SetText(world, m_PlayState, state.playState);
        profiler::util::SetText(world, m_Message, state.message);
        profiler::util::SetText(world, m_ItemCount, state.itemCount);

        const bool playing = !state.playState.empty();
        profiler::util::SetWidgetVisibility(world, m_PlayDot, playing ? se::ui::Visibility::Visible : se::ui::Visibility::Collapsed);
        world->GetComponent<se::ui::components::RectTransformComponent>(m_Message)->minX = playing
            ? StatusBarMargin + DotSize + DotSpacing + static_cast<float>(state.playState.size()) * CharacterWidth + PlayStateSpacing
            : StatusBarMargin;
        world->GetComponent<se::ui::components::RectTransformComponent>(m_Window)->needsLayout = true;
    }
}
