#include "MaterialEditor.h"

#include "engine/render/Material.h"

namespace se::editor::ui::properties
{
    DEFINE_PROPERTY_EDITOR(render::Material, MaterialEditor, Material);

    void MaterialEditor::Update()
    {
        ClassEditor::Update();

        auto* material = static_cast<render::Material*>(m_Value);
        material->SetRenderState(material->GetRenderState());
        material->AddShaderDefaults();
    }
}
