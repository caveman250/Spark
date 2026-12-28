#pragma once

#include "ClassEditor.h"

namespace se::editor::ui::properties
{
    class ParticleEmitterEditor : public ClassEditor
    {
    SPARK_CLASS()

    public:
        void ConstructUI(const PropertyEditorParams& params) override;
    };
}
