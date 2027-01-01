#pragma once

#include "ToolWindow.h"
#include "engine/ecs/ecs_fwd.h"

namespace se::editor::ui
{
    class PackageLogWindow : public ToolWindow
    {
    public:
        PackageLogWindow(Editor* editor) : ToolWindow(editor) {}
        void Update() override;
        void ConstructUI() override;
        void DestroyUI() override;

    private:
        ecs::Id m_InputBlocker;
        ecs::Id m_Log;
        size_t m_ShownLength = 0;
    };
}
