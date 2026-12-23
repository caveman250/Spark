#include "ProfilerWidgetUtil.h"

#include "engine/asset/AssetManager.h"
#include "engine/ecs/World.h"
#include "engine/math/Vec4.h"
#include "engine/render/MaterialInstance.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/ui/components/TextComponent.h"
#include "engine/ui/components/WidgetComponent.h"

namespace se::editor::ui::profiler::util
{
    std::shared_ptr<render::MaterialInstance> CreateBarMaterial(const util::Color color)
    {
        const auto material = asset::AssetManager::Get()->GetAsset<render::Material>(
            "/engine_assets/materials/editor_runtime_flat_color.sass");
        auto materialInstance = std::make_shared<render::MaterialInstance>(material);
        const math::Vec4 colorUniform(color.red, color.green, color.blue, 1.f);
        materialInstance->SetUniform("uniform_color", 1, &colorUniform);
        return materialInstance;
    }

    void SetText(ecs::World* world, const ecs::Id& entity, const std::string& value)
    {
        if (auto* text = world->GetComponent<se::ui::components::TextComponent>(entity); text && text->text != value)
        {
            text->text = value;
        }
    }

    void SetWidgetVisibility(ecs::World* world,
                             const ecs::Id& entity,
                             const se::ui::Visibility visibility)
    {
        if (auto* widget = world->GetComponent<se::ui::components::WidgetComponent>(entity);
            widget && widget->visibility != visibility)
        {
            widget->visibility = visibility;
            widget->dirty = true;
        }
    }

    void SetImageColor(ecs::World* world, const ecs::Id& entity, const util::Color color)
    {
        auto* image = world->GetComponent<se::ui::components::ImageComponent>(entity);
        if (!image || !image->materialInstance)
        {
            return;
        }
        const math::Vec4 colorUniform(color.red, color.green, color.blue, 1.f);
        image->materialInstance->SetUniform("uniform_color", 1, &colorUniform);
    }
}
