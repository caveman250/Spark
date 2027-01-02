#pragma once
#include "ToolWindow.h"
#include "properties/PropertyEditor.h"
#include "util/SearchPopupUtil.h"
#include "engine/ui/components/RectTransformComponent.h"

namespace se::asset
{
    template <typename T>
    class AssetReference;
    class Asset;
    class Font;
}

namespace se::ecs
{
    class World;
}

namespace se::ui::components
{
    struct VerticalBoxComponent;
}

namespace se::editor::ui
{
    namespace properties
    {
        class PropertyEditor;
    }

    struct PropertyList
    {
        std::string title = {};
        std::vector<properties::PropertyEditorParams> properties = {};
    };

    using PropertiesTarget = std::variant<std::monostate, ecs::Id, std::shared_ptr<asset::Asset>, PropertyList>;

    class PropertiesWindow : public ToolWindow
    {
    public:
        PropertiesWindow(Editor* editor, std::function<void()> onClose = {})
            : ToolWindow(editor)
            , m_OnClose(std::move(onClose))
        {}
        void Update() override;
        void ConstructUI() override;
        void DestroyUI() override;

        void RebuildProperties();
        void SetTarget(PropertiesTarget target);
        const PropertiesTarget& GetTarget() const { return m_Target; }

        const ecs::Id& GetWindow() const { return m_Window; }
        const ecs::Id& GetFooter() const { return m_Footer; }
    private:
        void AddEntityProperties(const ecs::Id& entity,
                                 ecs::World* world,
                                 const asset::AssetReference<asset::Font>& font);
        void AddFolderProperties(const std::string& path);
        void AddSingletonComponentProperties(reflect::ObjectBase* selectedSingletonComp);
        void CreateAddComponentButton(const ecs::Id& entity);
        void DestroyAddComponentButton();
        void StoreCollapsedComponents();
        void OpenComponentPicker();
        void AddPickedComponent(const std::string& typeName);
        void AddAssetProperties(const std::shared_ptr<asset::Asset>& asset,
                                ecs::World* world,
                                const asset::AssetReference<asset::Font>& font);

        void UpdateTitle() const;
        void AddPropertyList(const PropertyList& list);
        std::vector<const void*> GetInspectedComponents() const;
        void AddReplicatedProperty(const ecs::Id& entity, ecs::World* world);

        struct ReplicatedValue
        {
            ecs::Id entity;
            bool value = false;
            bool applied = false;
        };

        PropertiesTarget m_Target = {};
        std::function<void()> m_OnClose = {};
        std::vector<const void*> m_InspectedComponents = {};
        ecs::Id m_Window;
        // Never erased, as undo actions keep pointers to the values.
        std::unordered_map<uint64_t, ReplicatedValue> m_ReplicatedValues = {};
        std::unordered_map<std::string, bool> m_CollapsedComponents = {};
        std::vector<std::pair<std::string, ecs::Id>> m_ComponentHeaders = {};
        ecs::Id m_TitleText = ecs::InvalidEntity;
        ecs::Id m_ContentArea;
        ecs::Id m_ScrollContainer;
        ecs::Id m_AddComponentButton = ecs::InvalidEntity;
        ecs::Id m_ScrollBoxContent;
        ecs::Id m_Footer;
        bool m_Valid = false;
        bool m_OpenComponentPickerRequested = false;
        ecs::Id m_InspectedEntity = ecs::InvalidEntity;
        std::optional<se::ui::components::RectTransformComponent> m_AppliedRect = {};
        ecs::Id m_ComponentPickerEntity = ecs::InvalidEntity;
        SearchPopupUtil m_ComponentPicker = {};
        std::vector<std::shared_ptr<properties::PropertyEditor>> m_PropertyEditors = {};
    };
}
