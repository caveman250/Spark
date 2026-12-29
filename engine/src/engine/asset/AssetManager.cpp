#include "engine/asset/mesh/SkinnedModel.h"
#include "AssetManager.h"
#include "Asset.h"
#include "engine/Application.h"
#include "engine/render/Material.h"
#include "engine/render/MaterialInstance.h"
#include "engine/render/Renderer.h"
#include "engine/render/singleton_components/MeshRenderComponent.h"

namespace se::asset
{
    AssetManager* AssetManager::Get()
    {
        static AssetManager* s_Instance = new AssetManager();
        return s_Instance;
    }

    std::shared_ptr<Asset> AssetManager::GetAsset(const std::string& path,
                                                  reflect::Type* type)
    {
        std::lock_guard guard(m_Mutex);

        const auto it = m_AssetCache.find(path);
        if (it != m_AssetCache.end())
        {
            if (type == reflect::TypeResolver<render::MaterialInstance>::Get())
            {
                return std::make_shared<render::MaterialInstance>(*static_cast<render::MaterialInstance*>(it->second.get()));
            }

            return it->second;
        }

        const auto db = binary::Database::Load(path, true);
        if (!SPARK_VERIFY(db))
        {
            return nullptr;
        }

        auto root = db->GetRoot();
        std::shared_ptr<Asset> asset = std::shared_ptr<Asset>(static_cast<Asset*>(type->heap_constructor()));
        asset->m_Path = path;
        type->Deserialize(asset.get(), root, {});
        m_AssetCache.insert(std::make_pair(path,asset));

        if (type == reflect::TypeResolver<render::MaterialInstance>::Get())
        {
            return std::make_shared<render::MaterialInstance>(*static_cast<render::MaterialInstance*>(asset.get()));
        }

        return asset;
    }

    void AssetManager::ReleaseAsset(const std::string& path)
    {
        auto it = m_AssetCache.find(path);
        if (it != m_AssetCache.end())
        {
            m_AssetCache.erase(it);
        }
    }

#if SPARK_EDITOR
    std::vector<std::shared_ptr<render::Material>> AssetManager::GetCachedMaterialsUsing(const std::string& shaderPath)
    {
        std::lock_guard guard(m_Mutex);

        const auto uses = [&shaderPath](const auto& shaders)
        {
            return std::ranges::any_of(shaders, [&shaderPath](const auto& shader) { return shader.GetAssetPath() == shaderPath; });
        };

        std::vector<std::shared_ptr<render::Material>> ret = {};
        for (const auto& asset : m_AssetCache | std::views::values)
        {
            if (asset->GetReflectType() != reflect::TypeResolver<render::Material>::Get())
            {
                continue;
            }
            const auto material = std::static_pointer_cast<render::Material>(asset);
            if (uses(material->GetVertShaders()) || uses(material->GetFragShaders()))
            {
                ret.push_back(material);
            }
        }
        return ret;
    }

    void AssetManager::ForceReloadAsset(const std::string& path, reflect::Type* type)
    {
        render::Renderer::Get<render::Renderer>()->WaitForIdle();

        if (m_AssetCache.contains(path))
        {
            auto& asset = m_AssetCache.at(path);
            const auto db = binary::Database::Load(path, true);
            if (!SPARK_VERIFY(db))
            {
                return;
            }
            auto root = db->GetRoot();
            type->Deserialize(asset.get(), root, {});
            if (type == reflect::TypeResolver<render::Material>::Get())
            {
                static_cast<render::Material*>(asset.get())->PushState();
            }
            else if (type == reflect::TypeResolver<render::MaterialInstance>::Get())
            {
                static_cast<render::MaterialInstance*>(asset.get())->PushUniforms();
            }
            else if (type == reflect::TypeResolver<SkinnedModel>::Get())
            {
                static_cast<SkinnedModel*>(asset.get())->SetBuffers({}, {});
            }
            auto* meshRenderComp = Application::Get()->GetWorld()->GetSingletonComponent<render::singleton_components::MeshRenderComponent>();
            meshRenderComp->invalidatedMeshAssets.push_back(asset::AssetReference<Model>(path));
        }
    }
#endif
}
