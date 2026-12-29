#include "PreviewEditorMode.h"

#include "editor/Editor.h"
#include "engine/Application.h"
#include "engine/camera/ActiveCameraComponent.h"
#include "engine/io/VFS.h"
#include "engine/render/preview/PreviewRenderUtil.h"

namespace se::editor::modes
{
    PreviewEditorMode::PreviewEditorMode(Editor* editor, const std::shared_ptr<asset::Asset>& asset)
        : AssetEditorMode(editor, asset)
    {
    }

    PreviewEditorMode::~PreviewEditorMode() = default;

    void PreviewEditorMode::Enter()
    {
        AssetEditorMode::Enter();
        m_Editor->SelectAsset(m_Asset, true);

        if (const auto outline = CreateOutline())
        {
            m_OutlineWindow = std::make_unique<ui::AssetOutlineWindow>(m_Editor, [this]() { m_ExitRequested = true; });
            m_OutlineWindow->ConstructUI();
            m_OutlineWindow->SetRoot(*outline);
            m_Editor->ShowLeftPanel(m_OutlineWindow->GetWindow());
        }
        else
        {
            m_Editor->HideLeftPanel();
        }
    }

    void PreviewEditorMode::ShowShaderOutline(std::unique_ptr<ui::ShaderOutlineWindow> outline)
    {
        HideShaderOutline();
        m_ShaderOutline = std::move(outline);
        m_ShaderOutline->ConstructUI();
        if (m_OutlineWindow && m_Editor->SplitLeftPanel(m_ShaderOutline->GetWindow()))
        {
            return;
        }
        if (m_OutlineWindow)
        {
            m_OutlineWindow->DestroyUI();
            m_OutlineWindow = nullptr;
        }
        m_Editor->ShowLeftPanel(m_ShaderOutline->GetWindow());
    }

    void PreviewEditorMode::HideShaderOutline()
    {
        if (m_ShaderOutline)
        {
            m_Editor->UnsplitLeftPanel();
            m_ShaderOutline->DestroyUI();
            m_ShaderOutline = nullptr;
        }
    }

    void PreviewEditorMode::Exit()
    {
        m_Editor->ShowOutline();
        HideShaderOutline();
        if (m_OutlineWindow)
        {
            m_OutlineWindow->DestroyUI();
            m_OutlineWindow = nullptr;
        }
        AssetEditorMode::Exit();
    }

    void PreviewEditorMode::Update()
    {
        const auto& selected = m_Editor->GetSelectedAsset();
        const bool nothingSelected = !selected && !m_Editor->GetSelectedSingletonComponent() && m_Editor->GetSelectedEntities().empty();
        if (nothingSelected || (selected != m_Asset && IsPreviewedAsset(selected)))
        {
            m_Editor->SelectAsset(m_Asset, true);
        }

        if (m_RebuildRequested || NeedsRebuild())
        {
            Rebuild();
        }

        if (m_Scene)
        {
            UpdateScene(*m_Scene);
        }

        if (m_OutlineWindow)
        {
            m_OutlineWindow->Update();
        }
        if (m_ShaderOutline)
        {
            m_ShaderOutline->Update();
        }
    }

    void PreviewEditorMode::Save()
    {
        Editor::SaveAsset(m_Asset);
        m_RebuildRequested = true;
    }

    void PreviewEditorMode::Render(const size_t renderGroup)
    {
        if (m_Scene)
        {
            render::preview::SubmitPreviewScene(*m_Scene, renderGroup);
        }
    }

    bool PreviewEditorMode::WantsExit() const
    {
        return m_ExitRequested || !io::VFS::Get().Exists(m_Asset->m_Path);
    }

    bool PreviewEditorMode::IsPreviewedAsset(const std::shared_ptr<asset::Asset>& asset) const
    {
        return asset && asset->m_Path == m_Asset->m_Path;
    }

    bool PreviewEditorMode::Delete()
    {
        return IsPreviewedAsset(m_Editor->GetSelectedAsset());
    }

    void PreviewEditorMode::UpdateScene(render::preview::PreviewScene& scene)
    {
        auto* app = Application::Get();
        const auto* camera = app->GetWorld()->GetSingletonComponent<camera::ActiveCameraComponent>();
        const auto viewport = app->GetGameViewportSize();
        const float farPlane = std::max(100.f, math::Magnitude(camera->pos) * 4.f);

        scene.camera.pos = camera->pos;
        scene.camera.view = camera->view;
        const float aspect = static_cast<float>(viewport.x) / static_cast<float>(viewport.y);
        float fov = math::Radians(45.f);
        if (aspect < 1.f)
        {
            fov = 2.f * std::atan(std::tan(fov * 0.5f) / aspect);
        }
        scene.camera.proj = math::Perspective(fov, aspect, 0.1f, farPlane);
    }

    void PreviewEditorMode::Rebuild()
    {
        m_RebuildRequested = false;
        m_Scene = CreateScene();
        RefreshOutline();
    }

    void PreviewEditorMode::RefreshOutline()
    {
        if (const auto outline = CreateOutline(); outline && m_OutlineWindow)
        {
            m_OutlineWindow->SetRoot(*outline);
        }
    }
}
