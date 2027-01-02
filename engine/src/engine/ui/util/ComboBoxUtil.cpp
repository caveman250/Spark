#include "ComboBoxUtil.h"
#include "Widgets.generated.h"
#include "engine/asset/AssetManager.h"
#include "engine/ui/components/HoverHighlightComponent.h"
#include "engine/ui/components/MouseInputComponent.h"
#include "engine/ui/components/WidgetComponent.h"

namespace se::ui::util
{
    constexpr int padding = 4;
    constexpr int borderSize = 2;

    static void SetOptionHighlight(HoverHighlightComponent& hover, const bool selected)
    {
        hover.normal = std::make_shared<render::MaterialInstance>(selected ?
            "/engine_assets/materials/editor_tree_selected.sass" : "/engine_assets/materials/editor_darkbg.sass");
        hover.highlighted = std::make_shared<render::MaterialInstance>(selected ?
            "/engine_assets/materials/editor_tree_selected.sass" : "/engine_assets/materials/editor_tree_hovered.sass");
    }

    void CreateCollapsedEntity(ComboBoxParams& params, NewComboBox& ret, ecs::Id& collapsedText)
    {
        auto world = Application::Get()->GetWorld();
        auto assetManager = asset::AssetManager::Get();
        auto font = assetManager->GetAsset<asset::Font>("/engine_assets/fonts/CascadiaCode.sass");

        ret.comboBox->collapsedEntity = world->CreateEntity(params.scene, "ComboBox Collapsed");
        auto bgTransform = world->AddComponent<RectTransformComponent>(ret.comboBox->collapsedEntity);
        bgTransform->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        bgTransform->minHeight = params.minHeight;
        world->AddComponent<WidgetComponent>(ret.comboBox->collapsedEntity);
        auto image = world->AddComponent<ImageComponent>(ret.comboBox->collapsedEntity);
        image->materialInstance = std::make_shared<render::MaterialInstance>("/engine_assets/materials/editor_darkbg.sass");

        auto innerImageEntity = world->CreateEntity(params.scene, "Border");
        auto innerImage = world->AddComponent<ImageComponent>(innerImageEntity);
        innerImage->materialInstance = std::make_shared<render::MaterialInstance>("/engine_assets/materials/editor_darkbg.sass");
        auto innerTransform = world->AddComponent<RectTransformComponent>(innerImageEntity);
        innerTransform->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        innerTransform->minX = innerTransform->maxX = innerTransform->minY = innerTransform->maxY = borderSize;
        world->AddChild(ret.comboBox->collapsedEntity, innerImageEntity);

        collapsedText = world->CreateEntity(params.scene, "Label");
        auto text = world->AddComponent<TextComponent>(collapsedText);
        text->font = "/engine_assets/fonts/CascadiaCode.sass";
        text->fontSize = params.fontSize;
        text->text = params.options[params.selectedIndex];
        auto labelRect = world->AddComponent<RectTransformComponent>(collapsedText);
        labelRect->anchors = { .left = 0.f, .right = 1.f, .top = 0.5f, .bottom = 1.f };
        labelRect->minX = 4;
        labelRect->maxX = 2;
        labelRect->minY = -static_cast<float>(params.fontSize) / 2.f;
        world->AddChild(innerImageEntity, collapsedText);

        ecs::Id titleIndicator = world->CreateEntity(params.scene, "Collapsing Header Title Indicator");
        auto indicatorRect = world->AddComponent<RectTransformComponent>(titleIndicator);
        indicatorRect->anchors = { .left = 1.f, .right = 1.f, .top = 0.5f, .bottom = 0.5f };
        indicatorRect->minX = 12;
        indicatorRect->maxX = 4;
        indicatorRect->minY = -4;
        indicatorRect->maxY = 4;
        world->AddComponent<WidgetComponent>(titleIndicator);
        auto indicatorImage = world->AddComponent<ImageComponent>(titleIndicator);
        static std::shared_ptr<render::Material> indicatorMaterial = nullptr;
        if (!indicatorMaterial)
        {
            indicatorMaterial = std::make_shared<render::Material>(
                std::vector{ asset::AssetReference<asset::Shader>("/engine_assets/shaders/ui.sass") },
                std::vector{ asset::AssetReference<asset::Shader>("/engine_assets/shaders/alpha_texture.sass") });
            auto rs = render::RenderState();
            rs.srcBlend = render::BlendMode::SrcAlpha;
            rs.dstBlend = render::BlendMode::OneMinusSrcAlpha;
            indicatorMaterial->SetRenderState(rs);
        }
        static asset::AssetReference<asset::Texture> expanded_indicator_texture = "/engine_assets/textures/tree_node_indicator_expanded.sass";
        indicatorImage->materialInstance = std::make_shared<render::MaterialInstance>(indicatorMaterial);
        indicatorImage->materialInstance->SetUniform("Texture",
                                                     1,
                                                     &expanded_indicator_texture);
        world->AddChild(innerImageEntity, titleIndicator);

        world->AddChild(ret.id, ret.comboBox->collapsedEntity);
    }

    void CreateExpandedEntity(ComboBoxParams& params, NewComboBox& ret, ecs::Id collapsedText)
    {
        auto world = Application::Get()->GetWorld();
        auto assetManager = asset::AssetManager::Get();
        auto font = assetManager->GetAsset<asset::Font>("/engine_assets/fonts/CascadiaCode.sass");

        ret.comboBox->expandedEntity = world->CreateEntity(params.scene, "ComboBox Expanded");
        auto bgTransform = world->AddComponent<RectTransformComponent>(ret.comboBox->expandedEntity);
        bgTransform->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 0.f };
        world->AddComponent<WidgetComponent>(ret.comboBox->expandedEntity);
        world->AddComponent<MouseInputComponent>(ret.comboBox->expandedEntity);
        auto image = world->AddComponent<ImageComponent>(ret.comboBox->expandedEntity);
        auto bgMaterial = assetManager->GetAsset<render::Material>("/engine_assets/materials/editor_darkbg.sass");
        image->materialInstance = std::make_shared<render::MaterialInstance>(bgMaterial);

        auto innerImageEntity = world->CreateEntity(params.scene, "Border");
        auto innerImage = world->AddComponent<ImageComponent>(innerImageEntity);
        auto innerMaterial = assetManager->GetAsset<render::Material>("/engine_assets/materials/editor_darkbg.sass");
        innerImage->materialInstance = std::make_shared<render::MaterialInstance>(innerMaterial);
        auto innerTransform = world->AddComponent<RectTransformComponent>(innerImageEntity);
        innerTransform->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        innerTransform->minX = innerTransform->maxX = innerTransform->minY = innerTransform->maxY = borderSize;
        world->AddChild(ret.comboBox->expandedEntity, innerImageEntity);

        auto verticalBoxEntity = world->CreateEntity(params.scene, "Vertical Box");
        auto verticalBoxTransform = world->AddComponent<RectTransformComponent>(verticalBoxEntity);
        verticalBoxTransform->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 0.f };
        world->AddComponent<WidgetComponent>(verticalBoxEntity);
        auto verticalBox = world->AddComponent<VerticalBoxComponent>(verticalBoxEntity);
        verticalBox->paddingTop = 0;
        verticalBox->paddingLeft = 0;
        verticalBox->paddingRight = 0;
        world->AddChild(innerImageEntity, verticalBoxEntity);

        std::vector<ecs::Id> rows;
        for (size_t i = 0; i < params.options.size(); ++i)
        {
            rows.push_back(world->CreateEntity(params.scene, "Option"));
        }

        for (size_t i = 0; i < params.options.size(); ++i)
        {
            const auto& option = params.options[i];

            auto textEntity = world->CreateEntity(params.scene, "Label");
            auto text = world->AddComponent<TextComponent>(textEntity);
            text->font = "/engine_assets/fonts/CascadiaCode.sass";
            text->fontSize = params.fontSize;
            text->text = option;
            auto textRect = world->AddComponent<RectTransformComponent>(textEntity);
            textRect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
            textRect->minX = 4;
            textRect->minY = 4;
            text->wrap = text::WrapMode::Crop;
            world->AddComponent<WidgetComponent>(textEntity);

            const auto rowEntity = rows[i];
            auto rowRect = world->AddComponent<RectTransformComponent>(rowEntity);
            rowRect->minHeight = static_cast<float>(params.fontSize) + 8.f;
            world->AddComponent<WidgetComponent>(rowEntity);
            world->AddComponent<MouseInputComponent>(rowEntity);
            auto rowImage = world->AddComponent<ImageComponent>(rowEntity);
            auto hover = world->AddComponent<HoverHighlightComponent>(rowEntity);
            SetOptionHighlight(*hover, static_cast<int>(i) == params.selectedIndex);
            rowImage->materialInstance = hover->normal;
            world->AddChild(rowEntity, textEntity);
            world->AddChild(verticalBoxEntity, rowEntity);

            auto textButtonEntity = world->CreateEntity(params.scene, "Button");
            auto buttonRect = world->AddComponent<RectTransformComponent>(textButtonEntity);
            buttonRect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
            auto textButton = world->AddComponent<ButtonComponent>(textButtonEntity);
            textButton->onReleased.Subscribe([params, ret, i, world, collapsedText, option, rows](input::MouseButton, bool)
            {
                params.onItemSelected(static_cast<int>(i));
                auto comboBox = world->GetComponent<ComboBoxComponent>(ret.id);
                comboBox->collapsed = !comboBox->collapsed;

                auto text = world->GetComponent<TextComponent>(collapsedText);
                text->text = option;

                for (size_t row = 0; row < rows.size(); ++row)
                {
                    SetOptionHighlight(*world->GetComponent<HoverHighlightComponent>(rows[row]), row == i);
                }
            });
            auto optionWidget = world->AddComponent<WidgetComponent>(textButtonEntity);
            optionWidget->visibility = Visibility::Hidden;
            world->AddChild(rowEntity, textButtonEntity);
        }

        world->AddChild(ret.id, ret.comboBox->expandedEntity);
    }

    NewComboBox CreateComboBox(ComboBoxParams& params)
    {
        NewComboBox ret = {};

        auto world = Application::Get()->GetWorld();
        auto assetManager = asset::AssetManager::Get();
        auto font = assetManager->GetAsset<asset::Font>("/engine_assets/fonts/CascadiaCode.sass");

        ret.id = world->CreateEntity(params.scene, "ComboBox");
        ret.rectTransform = world->AddComponent<RectTransformComponent>(ret.id);
        ret.rectTransform->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 0.f };
        ret.rectTransform->minY = 0;
        ret.rectTransform->maxY = font->GetLineHeight(params.fontSize) + padding + borderSize * 2 + 0.5f;
        world->AddComponent<WidgetComponent>(ret.id);
        ret.comboBox = world->AddComponent<ComboBoxComponent>(ret.id);
        world->AddComponent<MouseInputComponent>(ret.id);

        CreateCollapsedEntity(params, ret, ret.collapsedText);
        CreateExpandedEntity(params, ret, ret.collapsedText);

        return ret;
    }
}
