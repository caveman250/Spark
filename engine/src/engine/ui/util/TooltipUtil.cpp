#include "TooltipUtil.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>

#include "engine/Application.h"
#include "engine/ecs/World.h"
#include "engine/render/MaterialInstance.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/TextComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/util/RectTransformUtil.h"
#include "platform/IWindow.h"

namespace se::ui::util
{
    namespace
    {
        // Sizes before content scaling, matched to the tooltip font.
        constexpr float CharacterWidth = 7.f;
        constexpr float LineHeight = 15.f;
        constexpr float MinimumWidth = 180.f;
        constexpr float MinimumHeight = 32.f;
        constexpr float PointerOffset = 14.f;

        void SetTooltipVisibility(ecs::World* world, const Tooltip& tooltip, const Visibility visibility)
        {
            if (auto* widget = world->GetComponent<components::WidgetComponent>(tooltip.entity);
                widget && widget->visibility != visibility)
            {
                widget->visibility = visibility;
                // Passes the new visibility on to the text.
                widget->dirty = true;
            }
        }

        // The size that fits the text, wrapping lines that are too long for the parent.
        math::Vec2 MeasureTooltip(const std::string_view text, const math::Vec2& parentSize, const float scale)
        {
            size_t longestLine = 0;
            for (size_t start = 0; start <= text.size();)
            {
                const auto end = std::min(text.find('\n', start), text.size());
                longestLine = std::max(longestLine, end - start);
                start = end + 1;
            }

            const auto maximumWidth = std::max(1.f, parentSize.x - 12.f * scale);
            const auto width = std::min(maximumWidth,
                std::max(MinimumWidth, static_cast<float>(longestLine) * CharacterWidth + 20.f) * scale);
            const auto charactersPerLine = std::max(1.f, (width - 16.f * scale) / (CharacterWidth * scale));

            float lineCount = 0.f;
            for (size_t start = 0; start <= text.size();)
            {
                const auto end = std::min(text.find('\n', start), text.size());
                lineCount += std::max(1.f, std::ceil(static_cast<float>(end - start) / charactersPerLine));
                start = end + 1;
            }

            const auto height = std::min(parentSize.y,
                std::max(MinimumHeight, lineCount * LineHeight + 8.f) * scale);
            return { width, height };
        }
    }

    Tooltip CreateTooltip(const ecs::Id& scene, const ecs::Id& parent)
    {
        auto* world = Application::Get()->GetWorld();
        Tooltip tooltip{ .parent = parent };

        tooltip.entity = world->CreateEntity(scene, "Tooltip");
        auto* tooltipTransform = world->AddComponent<se::ui::components::RectTransformComponent>(tooltip.entity);
        tooltipTransform->anchors = { 0.f, 0.f, 0.f, 0.f };
        tooltipTransform->needsLayout = true;
        auto* tooltipWidget = world->AddComponent<se::ui::components::WidgetComponent>(tooltip.entity);
        tooltipWidget->visibility = se::ui::Visibility::Hidden;
        auto* tooltipImage = world->AddComponent<se::ui::components::ImageComponent>(tooltip.entity);
        tooltipImage->materialInstance = std::make_shared<render::MaterialInstance>(
            "/engine_assets/materials/editor_darkbg.sass");

        tooltip.text = world->CreateEntity(scene, "Tooltip Text");
        auto* tooltipTextTransform = world->AddComponent<se::ui::components::RectTransformComponent>(tooltip.text);
        tooltipTextTransform->anchors = { 0.f, 1.f, 0.f, 1.f };
        tooltipTextTransform->minX = 6.f;
        tooltipTextTransform->maxX = -6.f;
        tooltipTextTransform->minY = 4.f;
        tooltipTextTransform->maxY = -4.f;
        auto* tooltipLabel = world->AddComponent<se::ui::components::TextComponent>(tooltip.text);
        tooltipLabel->font = "/engine_assets/fonts/CascadiaCode.sass";
        tooltipLabel->fontSize = 14;
        tooltipLabel->textColour = { 1.f, 1.f, 1.f };
        tooltipLabel->wrap = se::ui::text::WrapMode::WordChar;
        world->AddComponent<se::ui::components::WidgetComponent>(tooltip.text);
        world->AddChild(tooltip.entity, tooltip.text);
        world->AddChild(parent, tooltip.entity);

        return tooltip;
    }

    void ShowTooltip(const Tooltip& tooltip, const std::string_view text, const math::IntVec2& mousePosition)
    {
        auto* world = Application::Get()->GetWorld();
        const auto* parentTransform = world->GetComponent<components::RectTransformComponent>(tooltip.parent);
        auto* transform = world->GetComponent<components::RectTransformComponent>(tooltip.entity);
        auto* textTransform = world->GetComponent<components::RectTransformComponent>(tooltip.text);
        auto* textComponent = world->GetComponent<components::TextComponent>(tooltip.text);
        if (!parentTransform || !transform || !textTransform || !textComponent)
        {
            HideTooltip(tooltip);
            return;
        }
        textComponent->text = std::string(text);

        const auto scale = std::max(static_cast<float>(Application::Get()->GetWindow()->GetContentScale()), 0.001f);
        const auto parentSize = math::Vec2(parentTransform->rect.size);
        const auto size = MeasureTooltip(text, parentSize, scale);
        // Below and right of the pointer, pushed back inside the parent near its edges.
        const auto offset = math::Vec2(mousePosition - parentTransform->rect.topLeft);
        const auto left = std::clamp(offset.x + PointerOffset * scale, 0.f, std::max(0.f, parentSize.x - size.x));
        const auto top = std::clamp(offset.y + PointerOffset * scale, 0.f, std::max(0.f, parentSize.y - size.y));

        transform->minX = left / scale;
        transform->maxX = (left + size.x) / scale;
        transform->minY = top / scale;
        transform->maxY = (top + size.y) / scale;
        transform->needsLayout = true;
        // Placed now as well, so it doesn't trail the mouse by a frame.
        transform->rect = CalculateScreenSpaceRect(*transform, *parentTransform);
        textTransform->rect = CalculateScreenSpaceRect(*textTransform, *transform);
        textTransform->needsLayout = false;
        SetTooltipVisibility(world, tooltip, Visibility::Visible);
    }

    void HideTooltip(const Tooltip& tooltip)
    {
        SetTooltipVisibility(Application::Get()->GetWorld(), tooltip, Visibility::Hidden);
    }
}
