#include "TextureEditorMode.h"

#include "engine/Application.h"
#include "engine/asset/texture/Texture.h"
#include "engine/render/preview/PreviewSceneUtil.h"

namespace se::editor::modes
{
    std::optional<render::preview::PreviewScene> TextureEditorMode::CreateScene()
    {
        const auto texture = std::static_pointer_cast<asset::Texture>(m_Asset);
        if (texture->IsCube() || asset::texture::IsDepthFormat(texture->GetFormat()))
        {
            return std::nullopt;
        }
        return render::preview::CreateTexturePreviewScene(texture);
    }

    void TextureEditorMode::UpdateScene(render::preview::PreviewScene& scene)
    {
        constexpr float fov = 0.6f;
        constexpr float margin = 1.05f;

        const auto& texture = *std::static_pointer_cast<asset::Texture>(m_Asset);
        const float largest = static_cast<float>(std::max(texture.GetWidth(), texture.GetHeight()));
        const float halfWidth = static_cast<float>(texture.GetWidth()) / largest;
        const float halfHeight = static_cast<float>(texture.GetHeight()) / largest;

        const auto viewport = Application::Get()->GetGameViewportSize();
        const float aspect = static_cast<float>(viewport.x) / static_cast<float>(viewport.y);
        const float distance = std::max(halfHeight, halfWidth / aspect) / std::tan(fov / 2.f) * margin;

        scene.camera.pos = math::Vec3(0.f, 0.f, distance);
        scene.camera.view = math::LookAt(scene.camera.pos, math::Vec3(0.f, 0.f, 0.f), math::Vec3(0.f, 1.f, 0.f));
        scene.camera.proj = math::Perspective(fov, aspect, distance * 0.5f, distance * 2.f);
    }
}
