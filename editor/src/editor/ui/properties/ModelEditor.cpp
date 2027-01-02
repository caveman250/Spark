#include "ModelEditor.h"

#include <engine/Application.h>
#include <engine/ui/components/RectTransformComponent.h>

#include "engine/asset/mesh/Model.h"
#include "engine/asset/mesh/SkinnedModel.h"
#include "engine/asset/meta/MetaDataManager.h"
#include "engine/ui/components/TextComponent.h"
#include "engine/ui/util/SplitViewUtil.h"
#include "util/PropertyUtil.h"

namespace se::editor::ui::properties
{
    DEFINE_PROPERTY_EDITOR(se::asset::Model, ModelEditor, Model);
    DEFINE_PROPERTY_EDITOR(se::asset::SkinnedModel, ModelEditor, SkinnedModel);

    void ModelEditor::SetValue(void* value, const reflect::Type*)
    {
        m_Value = static_cast<asset::Asset*>(value);
    }

    void ModelEditor::ConstructUI(const PropertyEditorParams& params)
    {
        auto metaManager = asset::meta::MetaManager::Get();
        auto meta = metaManager->GetOrCreateMetaDataForAsset(m_Value);

        auto metaType = meta->GetReflectType();
        auto wrappedParams = params;
        wrappedParams.type = metaType;
        wrappedParams.value = meta.get();
        wrappedParams.resolve = [meta](const ecs::Id&) { return meta.get(); };
        m_WrappedEditor = CreatePropertyEditor(wrappedParams);

        m_TitleMode = params.titleModeOverride != PropertyTitleMode::None ?
            params.titleModeOverride :
            GetDefaultTitleMode();
    }

    void ModelEditor::Update()
    {
        m_WrappedEditor->Update();
    }
}
