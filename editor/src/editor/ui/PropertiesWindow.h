#pragma once
#include "ToolWindow.h"
#include "properties/PropertyEditor.h"
#include "util/SearchPopupUtil.h"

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

    class PropertiesWindow : public ToolWindow
    {
    public:
        PropertiesWindow(Editor* editor) : ToolWindow(editor) {}
        void Update() override;
        void ConstructUI() override;
        void DestroyUI() override;

        void RebuildProperties();

        const ecs::Id& GetWindow() const { return m_Window; }
    private:
        void AddEntityProperties(const ecs::Id& entity,
                                 ecs::World* world,
                                 const asset::AssetReference<asset::Font>& font);
        void AddFolderProperties(const std::string& path);
        void AddSingletonComponentProperties(reflect::ObjectBase* selectedSingletonComp);
        void OpenComponentPicker();
        void AddPickedComponent(const std::string& typeName);
        void AddAssetProperties(const std::shared_ptr<asset::Asset>& asset,
                                ecs::World* world,
                                const asset::AssetReference<asset::Font>& font);

        ecs::Id m_Window;
        ecs::Id m_ScrollBoxContent;
        bool m_Valid = false;
        bool m_OpenComponentPickerRequested = false;
        ecs::Id m_ComponentPickerEntity = ecs::InvalidEntity;
        SearchPopupUtil m_ComponentPicker = {};
        std::vector<std::shared_ptr<properties::PropertyEditor>> m_PropertyEditors = {};
    };
}
