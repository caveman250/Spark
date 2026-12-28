#pragma once

#include "AssetEditorMode.h"

namespace se::editor::modes
{
    class PrefabEditorMode : public AssetEditorMode
    {
    public:
        using AssetEditorMode::AssetEditorMode;

        void Enter() override;
        void Save() override;

        bool IsEditingPrefab() const override { return true; }
        math::Vec4 GetClearColour() const override { return { 0.2f, 0.2f, 0.6f, 1.f }; }

    protected:
        ecs::Id CreateRootEntity() override;
    };
}
