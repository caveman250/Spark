#pragma once

#include "ToolWindow.h"
#include "spark.h"

namespace se::particles
{
    struct ParticleEmitter;
}

namespace se::editor::modes
{
    class ParticleEditorMode;
}

namespace se::editor::ui
{
    class EmittersWindow : public ToolWindow
    {
    public:
        EmittersWindow(Editor* editor, modes::ParticleEditorMode* mode)
            : ToolWindow(editor)
            , m_Mode(mode)
        {}

        void Update() override;
        void ConstructUI() override;
        void DestroyUI() override;

        const ecs::Id& GetWindow() const { return m_Window; }

    private:
        struct Node
        {
            particles::ParticleEmitter* emitter = nullptr;
            ecs::Id node = {};
            ecs::Id text = {};
        };

        void RebuildNodes();
        void OpenContextMenu() const;

        modes::ParticleEditorMode* m_Mode = nullptr;
        ecs::Id m_Window = {};
        ecs::Id m_TreeView = {};
        std::vector<Node> m_Nodes = {};
    };
}
