#pragma once

#include "spark.h"
#include "engine/asset/Asset.h"
#include "engine/math/math.h"

namespace se::editor
{
    class Editor;
}

namespace se::editor::modes
{
    class EditorMode
    {
    public:
        explicit EditorMode(Editor* editor) : m_Editor(editor) {}
        virtual ~EditorMode() = default;

        virtual void Enter() {}
        virtual void Exit() {}
        virtual void Update() {}
        virtual bool WantsExit() const { return false; }
        virtual void Save() = 0;

        virtual bool IsEditingAsset() const { return false; }
        virtual bool IsEditingPrefab() const { return false; }
        virtual std::shared_ptr<asset::Asset> GetEditingAsset() const { return nullptr; }
        virtual ecs::Id GetRootEntity() const { return ecs::InvalidEntity; }
        virtual math::Vec4 GetClearColour() const { return { 0.1f, 0.1f, 0.1f, 1.f }; }
        virtual void Render(size_t) {}
        virtual bool ShowsGrid() const { return true; }
        virtual std::string GetOpenShader() const { return {}; }
        virtual bool IsPreviewedAsset(const std::shared_ptr<asset::Asset>&) const { return false; }

        virtual void OnPlayPressed();
        virtual void OnPausePressed();
        virtual bool IsPaused() const;
        virtual bool HasPlayControls() const { return !IsEditingAsset(); }

        virtual bool Copy() { return false; }
        virtual bool Cut() { return false; }
        virtual bool Paste() { return false; }
        virtual bool Delete() { return false; }

    protected:
        Editor* m_Editor = nullptr;
    };
}
