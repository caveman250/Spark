#include "ThumbnailCache.h"

#include "editor/ui/util/ShaderGraphViewUtil.h"
#include "engine/asset/AssetManager.h"
#include "engine/asset/binary/Database.h"
#include "engine/asset/shader/Shader.h"
#include "engine/asset/util/AssetUtil.h"
#include "engine/ui/util/CodeEditorUtil.h"
#include "engine/ui/util/SslHighlightUtil.h"
#include "engine/asset/shader/GraphShader.h"
#include "engine/ecs/SceneSaveData.h"
#include "engine/io/VFS.h"
#include "engine/profiling/Profiler.h"
#include "engine/render/Material.h"
#include "engine/render/MaterialInstance.h"
#include "engine/render/preview/PreviewSceneUtil.h"

namespace se::editor::thumbnails
{
    static constexpr uint32_t ThumbnailFileVersion = 2;
    static constexpr int MaxDiskLoadsPerFrame = 8;
    static const math::IntVec2 ThumbnailSize = { 256, 256 };

    static std::string GetCachePath(const std::string& assetPath)
    {
        std::string name = assetPath.substr(1);
        std::ranges::replace(name, '/', '+');
        return std::format("/tmp/thumbnails/{}.thumb", name);
    }

    static std::time_t GetStamp(const std::string& path, const std::vector<std::string>& dependencies)
    {
        auto& vfs = io::VFS::Get();
        std::time_t stamp = vfs.GetLastModified(path);
        for (const auto& dependency : dependencies)
        {
            stamp = std::max(stamp, vfs.GetLastModified(dependency));
        }
        return stamp;
    }

    static bool IsBlank(const std::vector<uint8_t>& pixels, const math::Vec4& clearColour)
    {
        const float background[3] = { clearColour.x, clearColour.y, clearColour.z };
        for (size_t i = 0; i < pixels.size(); i += 4)
        {
            for (size_t channel = 0; channel < 3; ++channel)
            {
                if (std::abs(pixels[i + channel] - background[channel] * 255.f) > 1.f)
                {
                    return false;
                }
            }
        }
        return true;
    }

    static std::shared_ptr<asset::Texture> CreateThumbnailTexture(const std::vector<uint8_t>& pixels, const math::IntVec2& size)
    {
        void* data = std::malloc(pixels.size());
        std::memcpy(data, pixels.data(), pixels.size());
        return asset::Texture::FromRawData(size.x, size.y, memory::BinaryBlob(data, pixels.size()), asset::texture::Format::RGBA8, asset::texture::Usage::Read);
    }

    template <typename T>
    static void Write(std::vector<char>& out, const T& value)
    {
        const auto* bytes = reinterpret_cast<const char*>(&value);
        out.insert(out.end(), bytes, bytes + sizeof(T));
    }

    template <typename T>
    static bool Read(const char*& cursor, const char* end, T& value)
    {
        if (static_cast<size_t>(end - cursor) < sizeof(T))
        {
            return false;
        }
        std::memcpy(&value, cursor, sizeof(T));
        cursor += sizeof(T);
        return true;
    }

    static void SaveThumbnail(const std::string& path,
                              const std::vector<std::string>& dependencies,
                              const std::time_t stamp,
                              const math::IntVec2& size,
                              const std::vector<uint8_t>& pixels)
    {
        std::vector<char> data = {};
        Write(data, ThumbnailFileVersion);
        Write(data, static_cast<int64_t>(stamp));
        Write(data, size.x);
        Write(data, size.y);
        Write(data, static_cast<uint32_t>(dependencies.size()));
        for (const auto& dependency : dependencies)
        {
            Write(data, static_cast<uint32_t>(dependency.size()));
            data.insert(data.end(), dependency.begin(), dependency.end());
        }
        data.insert(data.end(), pixels.begin(), pixels.end());
        io::VFS::Get().WriteBinary(GetCachePath(path), data.data(), data.size());
    }

    static std::shared_ptr<asset::Texture> LoadThumbnail(const std::string& path, std::vector<std::string>& dependencies, std::time_t& stamp)
    {
        auto& vfs = io::VFS::Get();
        const std::string cachePath = GetCachePath(path);
        if (!vfs.Exists(cachePath))
        {
            return nullptr;
        }

        size_t fileSize = 0;
        const std::unique_ptr<char, decltype(&std::free)> data(vfs.ReadBinary(cachePath, fileSize), &std::free);
        const char* cursor = data.get();
        const char* end = cursor + fileSize;

        uint32_t version = 0;
        int64_t savedStamp = 0;
        math::IntVec2 size = {};
        uint32_t dependencyCount = 0;
        if (!Read(cursor, end, version) || version != ThumbnailFileVersion || !Read(cursor, end, savedStamp) ||
            !Read(cursor, end, size.x) || !Read(cursor, end, size.y) || !Read(cursor, end, dependencyCount))
        {
            return nullptr;
        }

        std::vector<std::string> savedDependencies = {};
        for (uint32_t i = 0; i < dependencyCount; ++i)
        {
            uint32_t length = 0;
            if (!Read(cursor, end, length) || static_cast<size_t>(end - cursor) < length)
            {
                return nullptr;
            }
            savedDependencies.emplace_back(cursor, length);
            cursor += length;
        }

        const size_t pixelBytes = static_cast<size_t>(size.x) * size.y * 4;
        if (static_cast<size_t>(end - cursor) != pixelBytes || GetStamp(path, savedDependencies) != savedStamp)
        {
            return nullptr;
        }

        dependencies = savedDependencies;
        stamp = savedStamp;
        return CreateThumbnailTexture(std::vector<uint8_t>(cursor, end), size);
    }

    static std::optional<render::preview::PreviewScene> CreateScene(const std::string& path, std::vector<std::string>& dependencies)
    {
        const auto db = asset::binary::Database::Load(path, true);
        if (!db)
        {
            return std::nullopt;
        }

        const auto* type = reflect::TypeFromString(db->GetRoot().GetStruct().GetName());
        auto* assetManager = asset::AssetManager::Get();
        if (type == ecs::SceneSaveData::GetReflection())
        {
            return render::preview::CreateScenePreviewScene(path, dependencies);
        }
        if (type == ecs::Prefab::GetReflection())
        {
            return render::preview::CreatePrefabPreviewScene(*assetManager->GetAsset<ecs::Prefab>(path), dependencies);
        }
        if (type == particles::ParticleSystem::GetReflection())
        {
            return render::preview::CreateParticlePreviewScene(*assetManager->GetAsset<particles::ParticleSystem>(path), dependencies);
        }
        if (type == asset::Texture::GetReflection())
        {
            const auto texture = assetManager->GetAsset<asset::Texture>(path);
            if (texture->IsCube() || asset::texture::IsDepthFormat(texture->GetFormat()))
            {
                return std::nullopt;
            }
            return render::preview::CreateTexturePreviewScene(texture);
        }
        if (type == asset::Model::GetReflection())
        {
            return render::preview::CreateModelPreviewScene(*assetManager->GetAsset<asset::Model>(path));
        }
        if (type == asset::SkinnedModel::GetReflection())
        {
            return render::preview::CreateSkinnedModelPreviewScene(*assetManager->GetAsset<asset::SkinnedModel>(path));
        }
        if (type == asset::GraphShader::GetReflection())
        {
            const auto shader = std::static_pointer_cast<asset::GraphShader>(assetManager->GetAsset<asset::Shader>(path));
            se::ui::components::NodeGraphComponent view = {};
            view.font = "/engine_assets/fonts/CascadiaCode.sass";
            ui::util::BuildShaderGraphView(shader->m_Graph, view);
            return render::preview::CreateNodeGraphPreviewScene(view, ThumbnailSize);
        }
        if (type == asset::Shader::GetReflection())
        {
            const auto shader = assetManager->GetAsset<asset::Shader>(path);
            const std::string sourcePath = shader->m_SourcePath.empty() ? asset::util::GetSourcePath(path, ".ssl") : shader->m_SourcePath;
            if (!io::VFS::Get().Exists(sourcePath))
            {
                return std::nullopt;
            }
            se::ui::components::CodeEditorComponent view = {};
            view.font = "/engine_assets/fonts/CascadiaCode.sass";
            se::ui::util::SetCodeText(view, se::ui::util::SanitiseCodeText(io::VFS::Get().ReadText(sourcePath).c_str()));
            se::ui::util::ApplySslHighlight(view, {});
            return render::preview::CreateCodeEditorPreviewScene(view, ThumbnailSize);
        }
        if (type == render::Material::GetReflection())
        {
            const auto material = assetManager->GetAsset<render::Material>(path);
            if (material->GetVertShaders().empty() || material->GetFragShaders().empty())
            {
                return std::nullopt;
            }
            return render::preview::CreateMaterialPreviewScene(std::make_shared<render::MaterialInstance>(asset::AssetReference<render::Material>(path)));
        }
        if (type == render::MaterialInstance::GetReflection())
        {
            const auto instance = assetManager->GetAsset<render::MaterialInstance>(path);
            if (!instance->GetMaterial())
            {
                return std::nullopt;
            }
            dependencies.push_back(instance->GetMaterial()->m_Path);
            return render::preview::CreateMaterialPreviewScene(instance);
        }

        return std::nullopt;
    }

    std::shared_ptr<asset::Texture> ThumbnailCache::Get(const std::string& path) const
    {
        const auto it = m_Entries.find(path);
        return it == m_Entries.end() ? nullptr : it->second.texture;
    }

    bool ThumbnailCache::Contains(const std::string& path) const
    {
        return m_Entries.contains(path);
    }

    void ThumbnailCache::Request(const std::string& path)
    {
        const auto [it, added] = m_Entries.try_emplace(path);
        auto& entry = it->second;
        if (added || (!entry.queued && GetStamp(path, entry.dependencies) != entry.stamp))
        {
            Enqueue(path, entry);
        }
    }

    void ThumbnailCache::Invalidate(const std::string& path)
    {
        auto& entry = m_Entries[path];
        entry.forced = true;
        if (!entry.queued)
        {
            Enqueue(path, entry);
        }
    }

    void ThumbnailCache::Enqueue(const std::string& path, Entry& entry)
    {
        entry.queued = true;
        m_Queue.push_back(path);
    }

    void ThumbnailCache::CancelPending()
    {
        for (const auto& path : m_Queue)
        {
            const auto it = m_Entries.find(path);
            if (!it->second.texture && !it->second.forced)
            {
                m_Entries.erase(it);
            }
            else
            {
                it->second.queued = false;
                it->second.stamp = 0;
            }
        }
        m_Queue.clear();
    }

    void ThumbnailCache::Render()
    {
        SPARK_PROFILE_FUNCTION();

        if (m_Readback)
        {
            if (!m_Readback->complete)
            {
                return;
            }
            FinishCapture();
        }

        int diskLoads = 0;
        while (!m_Queue.empty() && diskLoads < MaxDiskLoadsPerFrame)
        {
            const std::string path = m_Queue.front();
            m_Queue.pop_front();
            auto& entry = m_Entries[path];
            entry.queued = false;

            if (!io::VFS::Get().Exists(path))
            {
                m_Entries.erase(path);
                continue;
            }

            if (!entry.forced)
            {
                if (const auto texture = LoadThumbnail(path, entry.dependencies, entry.stamp))
                {
                    entry.texture = texture;
                    ++diskLoads;
                    continue;
                }
            }

            if (StartCapture(path, entry))
            {
                return;
            }
            ++diskLoads;
        }
    }

    bool ThumbnailCache::StartCapture(const std::string& path, Entry& entry)
    {
        entry.forced = false;
        entry.dependencies.clear();
        auto scene = CreateScene(path, entry.dependencies);
        entry.stamp = GetStamp(path, entry.dependencies);
        if (!scene || scene->meshes.empty())
        {
            entry.texture = nullptr;
            return false;
        }

        m_Readback = m_Capture.Capture(*scene);
        m_CaptureBackground = scene->clearColour;
        m_CapturePath = path;
        return true;
    }

    void ThumbnailCache::FinishCapture()
    {
        const auto readback = std::exchange(m_Readback, nullptr);
        const auto it = m_Entries.find(m_CapturePath);
        if (it == m_Entries.end())
        {
            return;
        }

        auto& entry = it->second;
        if (readback->pixels.empty())
        {
            if (!entry.queued)
            {
                Enqueue(m_CapturePath, entry);
            }
            return;
        }

        if (IsBlank(readback->pixels, m_CaptureBackground))
        {
            entry.texture = nullptr;
            return;
        }

        for (size_t i = 3; i < readback->pixels.size(); i += 4)
        {
            readback->pixels[i] = 255;
        }
        entry.texture = CreateThumbnailTexture(readback->pixels, readback->size);
        SaveThumbnail(m_CapturePath, entry.dependencies, entry.stamp, readback->size, readback->pixels);
    }
}
