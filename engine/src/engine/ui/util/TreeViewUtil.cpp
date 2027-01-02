#include "TreeViewUtil.h"

#include "engine/Application.h"
#include "engine/asset/AssetReference.h"
#include "engine/asset/shader/Shader.h"
#include "engine/render/Material.h"
#include "engine/ui/components/ButtonComponent.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/ui/components/MouseInputComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/TreeNodeComponent.h"
#include "engine/ui/components/TreeViewComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/util/EditableTextUtil.h"

namespace se::ui::util
{
    ecs::Id CreateTreeView(TreeViewComponent** outTreeView, RectTransformComponent** outTransform, const ecs::Id& scene)
    {
        const auto world = Application::Get()->GetWorld();

        auto entity = world->CreateEntity(scene, "Tree View");
        *outTreeView = world->AddComponent<TreeViewComponent>(entity);
        *outTransform = world->AddComponent<RectTransformComponent>(entity);
        world->AddComponent<WidgetComponent>(entity);
        return entity;
    }

    NewTreeNode InsertTreeNode(const TreeNodeParams& params)
    {
        NewTreeNode ret = {};
        auto world = Application::Get()->GetWorld();

        params.treeViewRect->needsLayout = true;

        ret.entity = world->CreateEntity(params.scene, params.name);
        world->AddChild(params.parentNode, ret.entity);

        ret.treeNode = world->AddComponent<TreeNodeComponent>(ret.entity);
        ret.treeNode->contextOptions = params.contextOptions;
        ret.treeNode->collapsed = params.collapsed;
        ret.treeNode->treeView = params.treeViewEntity;
        std::function collapsedTreeViewCb = [treeViewEntity = ecs::Id(params.treeViewEntity)](bool)
        {
            auto world = Application::Get()->GetWorld();
            const auto treeView = world->GetComponent<TreeViewComponent>(treeViewEntity);
            treeView->dirty = true;
        };
        ret.treeNode->onCollapsedStateChange.Subscribe(std::move(collapsedTreeViewCb));

        world->AddComponent<RectTransformComponent>(ret.entity);
        world->AddComponent<WidgetComponent>(ret.entity);
        world->AddComponent<MouseInputComponent>(ret.entity);
        world->AddComponent<ImageComponent>(ret.entity);

        const auto editText = CreateEditableText(world, "/engine_assets/fonts/CascadiaCode.sass", 14, params.scene);
        ret.textEntity = editText.entity;
        ret.text = editText.text;
        SetEditTextMouseInputEnabled(editText.mouseInput, false);
        const auto textRect = world->AddComponent<RectTransformComponent>(editText.entity);
        textRect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        textRect->minX = params.icon.empty() ? 20.f : 42.f;
        textRect->maxX = 0;
        textRect->minY = 4;
        textRect->maxY = 0;
        world->AddChild(ret.entity, editText.entity);

        static asset::AssetReference<asset::Texture> expanded_indicator_texture = "/engine_assets/textures/editor_chevron_expanded.sass";
        static asset::AssetReference<asset::Texture> collapsed_indicator_texture = "/engine_assets/textures/editor_chevron_collapsed.sass";

        auto statusIcon = world->CreateEntity(params.scene, "Status Icon");
        const auto rect = world->AddComponent<RectTransformComponent>(statusIcon);
        rect->anchors = { .left = 0.f, .right = 0.f, .top = 0.5f, .bottom = 0.5f };
        rect->minX = 2;
        rect->maxX = 18;
        rect->minY = -8;
        rect->maxY = 8;
        world->AddComponent<ImageComponent>(statusIcon);
        const auto button = world->AddComponent<ButtonComponent>(statusIcon);
        const auto& indicator = params.collapsed ? collapsed_indicator_texture : expanded_indicator_texture;
        button->image = indicator;
        button->hoveredImage = indicator;
        button->pressedImage = indicator;
        std::function statusIconCallback = [world, entity = ret.entity, treeViewEntity = ecs::Id(params.treeViewEntity), statusIcon](input::MouseButton)
        {
            const auto buttonComp = Application::Get()->GetWorld()->GetComponent<ButtonComponent>(statusIcon);

            const auto treeView = world->GetComponent<TreeViewComponent>(treeViewEntity);
            const auto treeNode = world->GetComponent<TreeNodeComponent>(entity);
            const auto transform = world->GetComponent<RectTransformComponent>(treeViewEntity);

            treeNode->collapsed = !treeNode->collapsed;
            const auto& texture = treeNode->collapsed ? collapsed_indicator_texture : expanded_indicator_texture;
            buttonComp->image = texture;
            buttonComp->hoveredImage = texture;
            buttonComp->pressedImage = texture;
            treeView->dirty = true;
            transform->needsLayout = true;
        };
        button->onPressed.Subscribe(std::move(statusIconCallback));

        world->AddComponent<MouseInputComponent>(statusIcon);

        std::function collapsedImageCb = [statusIcon](const bool collapsed)
        {
            const auto image = Application::Get()->GetWorld()->GetComponent<ImageComponent>(statusIcon);
            if (collapsed)
            {
                image->materialInstance->SetUniform("Texture", 1, &collapsed_indicator_texture);
            }
            else
            {
                image->materialInstance->SetUniform("Texture", 1, &expanded_indicator_texture);
            }
        };
        ret.treeNode->onCollapsedStateChange.Subscribe(std::move(collapsedImageCb));

        world->AddChild(ret.entity, statusIcon);
        ret.treeNode->indicator = statusIcon;

        if (!params.icon.empty())
        {
            const auto icon = world->CreateEntity(params.scene, "Node Icon");
            const auto iconRect = world->AddComponent<RectTransformComponent>(icon);
            iconRect->anchors = { .left = 0.f, .right = 0.f, .top = 0.5f, .bottom = 0.5f };
            iconRect->minX = 21;
            iconRect->maxX = 37;
            iconRect->minY = -8;
            iconRect->maxY = 8;
            world->AddComponent<WidgetComponent>(icon);
            world->AddComponent<ImageComponent>(icon)->texture = params.icon;
            world->AddChild(ret.entity, icon);
        }

        return ret;
    }
}
