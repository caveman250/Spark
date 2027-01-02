#include "ShaderPanelUtil.h"

#include "engine/Application.h"
#include "engine/asset/AssetManager.h"
#include "engine/input/InputComponent.h"
#include "engine/render/Material.h"
#include "engine/render/MaterialInstance.h"
#include "engine/asset/font/Font.h"
#include "engine/time/TimeUtil.h"
#include "engine/ui/components/ButtonComponent.h"
#include "engine/ui/components/CollapsingHeaderComponent.h"
#include "engine/ui/components/EditableTextComponent.h"
#include "engine/ui/components/HoverHighlightComponent.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/ui/components/KeyInputComponent.h"
#include "engine/ui/components/MouseInputComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/TextComponent.h"
#include "engine/ui/components/VerticalBoxComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/util/CollapsingHeaderUtil.h"
#include "engine/ui/util/ComboBoxUtil.h"
#include "engine/ui/util/ContextMenuUtil.h"
#include "engine/ui/util/EditableTextUtil.h"
#include "engine/ui/util/RectTransformUtil.h"
#include "engine/ui/util/ScrollBoxUtil.h"
#include "engine/ui/util/WindowUtil.h"

namespace se::editor::ui::util
{
    using se::ui::Anchors;
    using se::ui::components::ButtonComponent;
    using se::ui::components::CollapsingHeaderComponent;
    using se::ui::components::EditableTextComponent;
    using se::ui::components::HoverHighlightComponent;
    using se::ui::components::ImageComponent;
    using se::ui::components::MouseInputComponent;
    using se::ui::components::RectTransformComponent;
    using se::ui::components::TextComponent;
    using se::ui::components::VerticalBoxComponent;
    using se::ui::components::WidgetComponent;

    static constexpr float BorderSize = 2.f;
    static constexpr const char* ContainerMaterial = "/engine_assets/materials/editor_containerbg.sass";
    static constexpr const char* PlusTexture = "/engine_assets/textures/editor_plus.sass";

    ecs::Id CreateWidget(const ecs::Id& scene, const ecs::Id& parent, const Anchors& anchors)
    {
        auto world = Application::Get()->GetWorld();
        const ecs::Id widget = world->CreateEntity(scene, "Shader Outline Widget");
        world->AddComponent<RectTransformComponent>(widget)->anchors = anchors;
        world->AddComponent<WidgetComponent>(widget);
        world->AddChild(parent, widget);
        return widget;
    }

    RectTransformComponent& GetRect(const ecs::Id& entity)
    {
        return *Application::Get()->GetWorld()->GetComponent<RectTransformComponent>(entity);
    }

    void SetImage(const ecs::Id& entity, const char* material)
    {
        auto world = Application::Get()->GetWorld();
        world->AddComponent<ImageComponent>(entity)->materialInstance = std::make_shared<render::MaterialInstance>(material);
    }

    ecs::Id CreateBox(const ecs::Id& scene, const ecs::Id& parent, const float spacing)
    {
        const ecs::Id box = CreateWidget(scene, parent, { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 0.f });
        Application::Get()->GetWorld()->AddComponent<VerticalBoxComponent>(box)->spacing = spacing;
        return box;
    }

    ecs::Id AddText(const ecs::Id& scene, const ecs::Id& parent, const std::string& label,
                           const Anchors& anchors, const int fontSize)
    {
        const ecs::Id entity = CreateWidget(scene, parent, anchors);
        auto* text = Application::Get()->GetWorld()->AddComponent<TextComponent>(entity);
        text->font = PanelFontPath;
        text->fontSize = fontSize;
        text->wrap = se::ui::text::WrapMode::Crop;
        text->text = label;
        return entity;
    }

    ecs::Id AddEditableText(const ecs::Id& scene, const ecs::Id& parent, std::function<void(const std::string&)> onCommitted)
    {
        auto world = Application::Get()->GetWorld();
        const auto field = se::ui::util::CreateEditableText(world, PanelFontPath, PanelFontSize, scene);
        field.text->wrap = se::ui::text::WrapMode::Crop;
        field.text->onComitted.Subscribe(std::move(onCommitted));
        world->AddComponent<RectTransformComponent>(field.entity)->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        world->AddChild(parent, field.entity);
        return field.entity;
    }

    void AddIconButton(const ecs::Id& entity, const char* texture, std::function<void()> onClick)
    {
        auto* button = Application::Get()->GetWorld()->AddComponent<ButtonComponent>(entity);
        button->image = texture;
        button->hoveredImage = texture;
        button->pressedImage = texture;
        button->onReleased.Subscribe([onClick = std::move(onClick)](input::MouseButton, bool)
        {
            onClick();
        });
    }

    Section CreateSection(const ecs::Id& scene, const ecs::Id& parent, const std::string& title, std::function<void()> onAdd)
    {
        auto world = Application::Get()->GetWorld();

        ecs::Id titleContainer = {};
        ecs::Id contents = {};
        CollapsingHeaderComponent* header = nullptr;
        const ecs::Id entity = se::ui::util::CreateCollapsingHeader(world, title, titleContainer, contents, &header, false, true, scene);
        world->AddChild(parent, entity);
        GetRect(AddText(scene, titleContainer, title, { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f })).minY = 5.f;

        const ecs::Id content = CreateBox(scene, contents, 10.f);
        GetRect(content).minX = 5.f;
        GetRect(content).minY = 5.f;

        const ecs::Id background = CreateWidget(scene, content, { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 0.f });
        GetRect(background).minX = GetRect(background).maxX = 5.f;
        SetImage(background, ContainerMaterial);
        const ecs::Id list = CreateBox(scene, background, 5.f);

        if (!onAdd)
        {
            return { entity, list };
        }
        const ecs::Id buttonRow = CreateWidget(scene, list, { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 0.f });
        const ecs::Id button = CreateWidget(scene, buttonRow, { .left = 1.f, .right = 1.f, .top = 0.f, .bottom = 0.f });
        GetRect(button).minX = 15.f;
        GetRect(button).maxY = 15.f;
        AddIconButton(button, PlusTexture, std::move(onAdd));

        return { entity, list };
    }

    void Invalidate(const Section& section)
    {
        auto world = Application::Get()->GetWorld();
        auto* header = world->GetComponent<CollapsingHeaderComponent>(section.header);
        if (header->collapsed)
        {
            header->lastCollapsed = false;
        }
        se::ui::util::InvalidateParent(section.list, nullptr);
    }
}
