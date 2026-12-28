#pragma once

#include "EditorMode.h"

namespace se::editor::modes
{
    class AssetEditorMode : public EditorMode
    {
    public:
        AssetEditorMode(Editor* editor, const std::shared_ptr<asset::Asset>& asset)
            : EditorMode(editor)
            , m_Asset(asset)
        {}

        void Enter() override;
        void Exit() override;

        bool IsEditingAsset() const override { return true; }
        std::shared_ptr<asset::Asset> GetEditingAsset() const override { return m_Asset; }
        ecs::Id GetRootEntity() const override { return m_Root; }

    protected:
        virtual ecs::Id CreateRootEntity() = 0;
        virtual math::Vec3 GetCameraPos() const { return { 7.2f, 5.7f, 12.9f }; }
        virtual math::Vec3 GetCameraRot() const { return { -0.27f, 3.64f, 0.f }; }

        std::shared_ptr<asset::Asset> m_Asset = nullptr;
        ecs::Id m_Root = ecs::InvalidEntity;

    private:
        size_t m_TransactionPosition = 0;
    };
}
