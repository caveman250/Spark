#include "PropertyUtil.h"
#include "editor/Transactions.h"
#include "editor/ui/Style.h"
#include "engine/Application.h"
#include "engine/ui/components/TextComponent.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/render/MaterialInstance.h"
#include "engine/asset/AssetManager.h"

namespace se::editor::ui::properties::util
{
    ecs::Id CreateMissingPropertyEditorText(reflect::Type* type, float leftAnchor, int minY)
    {
        auto app = Application::Get();
        auto editor = app->GetEditor();
        auto world = app->GetWorld();
        auto textEntity = world->CreateEntity(editor->GetEditorScene(), "MissingPropertyEditorText");
        auto text = world->AddComponent<se::ui::components::TextComponent>(textEntity);
        text->font = style::FontPath;
        text->fontSize = style::FontSize;
        text->text = std::format("Missing Property Editor of type {}.",
                                 type->GetTypeName(nullptr));
        text->wrap = se::ui::text::WrapMode::WordChar;
        auto transform = world->AddComponent<se::ui::components::RectTransformComponent>(textEntity);
        transform->minX = 5;
        transform->maxX = 5;
        transform->minY = static_cast<float>(minY);
        transform->anchors = { leftAnchor, 1.f, 0.f, 0.f };
        world->AddComponent<se::ui::components::WidgetComponent>(textEntity);

        return textEntity;
    }

    PropertyField CreateField(const std::string& name, const ecs::Id& parent, const PropertyEditorParams& params)
    {
        auto* app = Application::Get();
        auto* world = app->GetWorld();
        const auto scene = app->GetEditor()->GetEditorScene();

        PropertyField field = {};
        field.root = world->CreateEntity(scene, name);
        auto* rootRect = world->AddComponent<RectTransformComponent>(field.root);
        rootRect->anchors = { .left = params.constructTitle ? params.valueAnchor : 0.f, .right = 1.f, .top = 0.f, .bottom = 0.f };
        rootRect->maxY = PropertyRowHeight;
        world->AddComponent<WidgetComponent>(field.root);
        world->AddComponent<ImageComponent>(field.root)->materialInstance =
            std::make_shared<render::MaterialInstance>("/engine_assets/materials/editor_darkbg.sass");
        world->AddChild(parent, field.root);

        field.inner = world->CreateEntity(scene, "Field");
        world->AddComponent<ImageComponent>(field.inner)->materialInstance =
            std::make_shared<render::MaterialInstance>("/engine_assets/materials/editor_darkbg.sass");
        auto* innerRect = world->AddComponent<RectTransformComponent>(field.inner);
        innerRect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        innerRect->minX = innerRect->maxX = innerRect->minY = innerRect->maxY = 1;
        world->AddChild(field.root, field.inner);

        if (params.accent)
        {
            const auto strip = world->CreateEntity(scene, "Accent");
            auto* image = world->AddComponent<ImageComponent>(strip);
            image->materialInstance = std::make_shared<render::MaterialInstance>("/engine_assets/materials/editor_runtime_flat_color.sass");
            image->materialInstance->SetUniform("uniform_color", 1, &*params.accent);
            auto* stripRect = world->AddComponent<RectTransformComponent>(strip);
            stripRect->anchors = { .left = 0.f, .right = 0.f, .top = 0.f, .bottom = 1.f };
            stripRect->maxX = 3;
            world->AddChild(field.root, strip);
        }

        return field;
    }

    void SetFieldActive(const PropertyField& field, const bool active)
    {
        if (auto* image = Application::Get()->GetWorld()->GetComponent<ImageComponent>(field.root))
        {
            image->materialInstance = std::make_shared<render::MaterialInstance>(active ?
                "/engine_assets/materials/editor_tree_selected.sass" : "/engine_assets/materials/editor_darkbg.sass");
        }
    }

    std::string GetDisplayName(std::string_view name)
    {
        if (name.starts_with("m_"))
        {
            name.remove_prefix(2);
        }

        const auto isUpper = [&name](const size_t i) { return std::isupper(static_cast<unsigned char>(name[i])) != 0; };
        std::string ret = {};
        for (size_t i = 0; i < name.size(); ++i)
        {
            if (name[i] == '_')
            {
                ret += ' ';
                continue;
            }

            const bool afterSpace = ret.empty() || ret.back() == ' ';
            const bool startsWord = i > 0 && isUpper(i) &&
                (std::islower(static_cast<unsigned char>(name[i - 1])) ||
                 (isUpper(i - 1) && i + 1 < name.size() && std::islower(static_cast<unsigned char>(name[i + 1]))));
            if (startsWord && !afterSpace)
            {
                ret += ' ';
            }
            ret += ret.empty() || ret.back() == ' ' ? static_cast<char>(std::toupper(static_cast<unsigned char>(name[i]))) : name[i];
        }
        return ret;
    }

    std::string GetDisplayName(const reflect::Class::Member& member)
    {
        return member.displayName ? std::string(member.displayName) : GetDisplayName(std::string_view(member.name));
    }

    std::string GetComponentDisplayName(std::string_view typeName)
    {
        constexpr std::string_view suffix = "Component";
        if (typeName.size() > suffix.size() && typeName.ends_with(suffix))
        {
            typeName.remove_suffix(suffix.size());
        }
        return GetDisplayName(typeName);
    }

    PropertyResolver ResolveChild(const PropertyResolver& parent, std::function<void*(void*)> getChild)
    {
        return [parent, getChild = std::move(getChild)](const ecs::Id& entity) -> void*
        {
            void* value = parent(entity);
            return value ? getChild(value) : nullptr;
        };
    }

    static EntityAction CreateEdit(const PropertyResolver& resolve, std::function<void(void*)> edit)
    {
        return [resolve, edit = std::move(edit)](const TransactionEntities& entities)
        {
            if (void* value = resolve(entities[0]))
            {
                edit(value);
            }
        };
    }

    void PushEdit(const PropertyTarget& target, std::function<void(void*)> apply, std::function<void(void*)> undo)
    {
        Transactions::Get()->PushEntityAction({ target.entity },
            CreateEdit(target.resolve, std::move(apply)),
            CreateEdit(target.resolve, std::move(undo)));
    }
}
