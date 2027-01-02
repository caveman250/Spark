#pragma once

#include "AssetEditorMode.h"
#include "editor/ui/EmittersWindow.h"
#include "engine/particles/ParticleSystem.h"

namespace se::editor::modes
{
    class ParticleEditorMode : public AssetEditorMode
    {
    public:
        ParticleEditorMode(Editor* editor, const std::shared_ptr<asset::Asset>& asset);
        ~ParticleEditorMode() override;

        void Enter() override;
        void Exit() override;
        void Update() override;
        void Save() override;

        math::Vec4 GetClearColour() const override { return { 0.12f, 0.12f, 0.16f, 1.f }; }

        void OnPlayPressed() override;
        void OnPausePressed() override;
        bool IsPaused() const override { return m_Paused; }
        bool HasPlayControls() const override { return true; }

        bool Copy() override;
        bool Cut() override;
        bool Paste() override;
        bool Delete() override;

        const std::vector<particles::ParticleEmitter*>& GetEmitters() const { return m_Emitters; }
        particles::ParticleEmitter* GetSelectedEmitter() const;
        void SelectEmitter(particles::ParticleEmitter* emitter);
        void AddEmitter();
        void DuplicateEmitter(particles::ParticleEmitter* emitter);
        void RemoveEmitter(particles::ParticleEmitter* emitter);
        void MoveEmitter(particles::ParticleEmitter* emitter, int offset);
        void ToggleEmitter(particles::ParticleEmitter* emitter);
        void RequestExit() { m_ExitRequested = true; }
        bool WantsExit() const override { return m_ExitRequested; }

    protected:
        ecs::Id CreateRootEntity() override;
        math::Vec3 GetCameraPos() const override { return { 3.6f, 3.4f, 6.4f }; }

    private:
        particles::ParticleEmitter* StoreEmitter(const particles::ParticleEmitter& emitter);
        void InsertEmitter(const particles::ParticleEmitter& emitter, size_t index);
        void SetEmitters(const std::vector<particles::ParticleEmitter*>& emitters);
        std::vector<particles::ParticleEmitter> CopyEmitters() const;

        std::vector<std::unique_ptr<particles::ParticleEmitter>> m_EmitterStorage = {};
        std::vector<particles::ParticleEmitter*> m_Emitters = {};
        std::shared_ptr<particles::ParticleSystem> m_Preview = nullptr;
        std::optional<particles::ParticleEmitter> m_Clipboard = {};
        std::unique_ptr<ui::EmittersWindow> m_EmittersWindow = nullptr;
        float m_RestartTimer = 0.f;
        bool m_Paused = false;
        bool m_ExitRequested = false;
    };
}
