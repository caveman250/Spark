#include "PreviewSceneUtil.h"

#include "engine/Application.h"
#include "engine/ui/util/CodeEditorMesh.h"
#include "engine/ui/util/NodeGraphMesh.h"
#include "platform/IWindow.h"

#include "engine/animation/util/PoseUtil.h"
#include "engine/asset/AssetManager.h"
#include "engine/asset/binary/Database.h"
#include "engine/asset/shader/Shader.h"
#include "engine/asset/shader/ast/InputPortNode.h"
#include "engine/ecs/SceneSaveData.h"
#include "engine/ecs/components/MeshComponent.h"
#include "engine/ecs/components/RootComponent.h"
#include "engine/ecs/components/SkinnedMeshComponent.h"
#include "engine/ecs/components/TransformComponent.h"
#include "engine/ecs/util/TransformUtil.h"
#include "engine/particles/components/ParticleSystemComponent.h"
#include "engine/particles/util/ParticleUtil.h"
#include "engine/reflect/Util.h"
#include "engine/render/Material.h"
#include "engine/render/MaterialInstance.h"
#include "engine/render/Renderer.h"
#include "engine/render/util/LightUtil.h"
#include "engine/render/util/SkinningUtil.h"

#include <numbers>

namespace se::render::preview
{
    static constexpr float PreviewFov = 0.6f;
    static constexpr float PreviewFramingMargin = 1.05f;
    static constexpr int SphereSegments = 48;
    static constexpr int SphereRings = 32;

    static constexpr const char* GreyMaterial = "/engine_assets/materials/M_DefaultLitNoTexture.sass";
    static constexpr const char* SkinnedGreyMaterial = "/engine_assets/materials/M_SkinnedLitNoTexture.sass";
    static constexpr const char* TextureMaterial = "/engine_assets/materials/M_PreviewTexture.sass";

    static void FrameCamera(PreviewScene& scene, const math::Vec3& center, const float radius, const math::Vec3& direction)
    {
        const float distance = radius / std::sin(PreviewFov / 2.f) * PreviewFramingMargin;
        const math::Vec3 forward = math::Normalized(direction) * -1.f;
        const math::Vec3 right = math::Normalized(math::Cross(forward, math::Vec3(0.f, 1.f, 0.f)));
        const math::Vec3 up = math::Cross(right, forward);

        scene.camera.pos = center - forward * distance;
        scene.camera.view = math::LookAt(scene.camera.pos, center, math::Vec3(0.f, 1.f, 0.f));
        scene.camera.proj = math::Perspective(PreviewFov, 1.f, std::max(distance - radius * 2.f, distance * 0.01f), distance + radius * 2.f);

        DirLight key = {};
        key.dir = math::Normalized(forward + right * 0.6f - up * 0.9f);
        key.color = math::Vec3(3.f, 3.f, 3.f);
        key.castShadow = false;

        DirLight fill = {};
        fill.dir = math::Normalized(forward * 0.2f - right - up * 0.1f);
        fill.color = math::Vec3(0.8f, 0.85f, 1.f);
        fill.castShadow = false;

        scene.lights.dirLights = { key, fill };
    }

    template <typename T>
    static PreviewMesh CreatePreviewMesh(const T& source, const std::shared_ptr<MaterialInstance>& materialInstance)
    {
        T mesh = source;
        mesh.normals.resize(mesh.vertices.size(), math::Vec3(0.f, 1.f, 0.f));
        mesh.uvs.resize(mesh.vertices.size(), math::Vec2(0.f, 0.f));

        auto* renderer = Renderer::Get<Renderer>();
        PreviewMesh ret = {};
        ret.vertexBuffer = renderer->CreateVertexBuffer(mesh);
        ret.indexBuffer = renderer->CreateIndexBuffer(mesh);
        ret.materialInstance = materialInstance;
        return ret;
    }

    static void FrameMesh(PreviewScene& scene, const asset::StaticMesh& mesh)
    {
        math::Vec3 boundsMin = mesh.vertices.front();
        math::Vec3 boundsMax = mesh.vertices.front();
        for (const auto& vertex : mesh.vertices)
        {
            boundsMin = math::Min(boundsMin, vertex);
            boundsMax = math::Max(boundsMax, vertex);
        }
        const float radius = std::max(math::Magnitude(boundsMax - boundsMin) / 2.f, 0.001f);
        FrameCamera(scene, (boundsMin + boundsMax) / 2.f, radius, math::Vec3(1.f, 0.7f, 1.f));
    }

    static asset::SkinnedMesh CreateSphereMesh()
    {
        asset::SkinnedMesh mesh = {};
        for (int ring = 0; ring <= SphereRings; ++ring)
        {
            const float v = static_cast<float>(ring) / SphereRings;
            const float phi = v * std::numbers::pi_v<float>;
            for (int segment = 0; segment <= SphereSegments; ++segment)
            {
                const float u = static_cast<float>(segment) / SphereSegments;
                const float theta = (u * 2.f + 1.f) * std::numbers::pi_v<float>;
                const math::Vec3 normal(std::sin(phi) * std::sin(theta), std::cos(phi), std::sin(phi) * std::cos(theta));
                mesh.vertices.push_back(normal);
                mesh.normals.push_back(normal);
                mesh.uvs.emplace_back(u, v);
                mesh.boneIndices.emplace_back(0, 0, 0, 0);
                mesh.boneWeights.emplace_back(1.f, 0.f, 0.f, 0.f);
            }
        }

        for (int ring = 0; ring < SphereRings; ++ring)
        {
            for (int segment = 0; segment < SphereSegments; ++segment)
            {
                const uint32_t top = ring * (SphereSegments + 1) + segment;
                const uint32_t bottom = top + SphereSegments + 1;
                mesh.indices.insert(mesh.indices.end(), { top, bottom, bottom + 1, top, bottom + 1, top + 1 });
            }
        }

        return mesh;
    }

    static bool CanRenderOnSphere(Material& material, const bool skinned)
    {
        if (material.GetColorFormat() != asset::texture::Format::BGRA8 ||
            material.GetDepthFormat() != asset::texture::Format::Depth32 ||
            material.GetRenderState().drawMode != DrawMode::Triangles)
        {
            return false;
        }

        bool hasProjection = false;
        for (const auto& shader : material.GetVertShaders())
        {
            hasProjection |= shader.GetAsset()->GetUniformVariables().contains("proj");
            for (const auto& port : shader.GetAsset()->GetInputPorts() | std::views::values)
            {
                const auto& name = port->GetPortName();
                if (name == "VertexColour" || (!skinned && name.starts_with("VertexBone")))
                {
                    return false;
                }
            }
        }

        return hasProjection;
    }

    struct SceneBuilder
    {
        PreviewScene scene = {};
        std::vector<std::string>& dependencies;
        std::map<std::string, PreviewMesh> modelBuffers = {};
        math::Vec3 boundsMin = math::Vec3::Max();
        math::Vec3 boundsMax = math::Vec3::Max() * -1.f;
        bool useSceneLights = false;
    };

    static void AddDependency(SceneBuilder& builder, const std::string& path)
    {
        if (!std::ranges::contains(builder.dependencies, path))
        {
            builder.dependencies.push_back(path);
        }
    }

    template <typename TMeshComponent>
    static std::shared_ptr<MaterialInstance> CreateComponentMaterial(SceneBuilder& builder, const TMeshComponent& component)
    {
        auto* assetManager = asset::AssetManager::Get();
        std::shared_ptr<MaterialInstance> materialInstance = nullptr;
        if (component.materialInstanceAsset.IsSet())
        {
            AddDependency(builder, component.materialInstanceAsset.GetAssetPath());
            materialInstance = assetManager->GetAsset<MaterialInstance>(component.materialInstanceAsset.GetAssetPath());
        }
        else if (component.materialAsset.IsSet())
        {
            materialInstance = std::make_shared<MaterialInstance>(asset::AssetReference<Material>(component.materialAsset.GetAssetPath()));
        }
        else if (const auto& model = component.model.GetAsset(); model->HasMaterial())
        {
            materialInstance = std::make_shared<MaterialInstance>(asset::AssetReference<Material>(model->GetMaterialReference().GetAssetPath()));
        }

        if (!materialInstance || !materialInstance->GetMaterial())
        {
            return nullptr;
        }

        AddDependency(builder, materialInstance->GetMaterial()->m_Path);
        return materialInstance;
    }

    template <typename TMeshComponent>
    static void AddMesh(SceneBuilder& builder, const TMeshComponent& component, const math::Mat4& transform)
    {
        if (!component.visible || !component.model.IsSet())
        {
            return;
        }

        constexpr bool skinned = std::is_same_v<TMeshComponent, ecs::components::SkinnedMeshComponent>;
        const auto& model = component.model.GetAsset();
        if (!model || model->GetMesh().vertices.empty())
        {
            return;
        }

        const auto materialInstance = CreateComponentMaterial(builder, component);
        if (!materialInstance || util::MaterialUsesSkinning(*materialInstance->GetMaterial()) != skinned)
        {
            return;
        }

        const std::string& path = component.model.GetAssetPath();
        AddDependency(builder, path);
        auto it = builder.modelBuffers.find(path);
        if (it == builder.modelBuffers.end())
        {
            auto previewMesh = CreatePreviewMesh(model->GetMesh(), nullptr);
            if constexpr (skinned)
            {
                animation::util::EvaluatePose(model->GetBones(), {}, previewMesh.boneMatrices);
            }
            it = builder.modelBuffers.emplace(path, previewMesh).first;
        }

        PreviewMesh mesh = it->second;
        mesh.materialInstance = materialInstance;
        mesh.transform = transform;
        builder.scene.meshes.push_back(mesh);

        for (const auto& vertex : model->GetMesh().vertices)
        {
            const math::Vec3 world = transform * math::Vec4(vertex, 1.f);
            builder.boundsMin = math::Min(builder.boundsMin, world);
            builder.boundsMax = math::Max(builder.boundsMax, world);
        }
    }

    static FrameBufferHandle CreateShadowMap(const int size)
    {
        return Renderer::Get<Renderer>()->CreateFrameBuffer(asset::texture::Format::None, asset::texture::Format::Depth32, math::IntVec2(size));
    }

    static void AddPointLight(PreviewScene& scene, PointLight light)
    {
        auto* renderer = Renderer::Get<Renderer>();
        auto& frameBuffers = scene.pointShadowFrameBuffers.emplace_back();
        if (light.castShadow)
        {
            util::SetPointLightShadowViews(light, renderer->GetRenderAPIType() == RenderAPI::Metal);
            light.shadowMap = asset::Texture::CreateCube(PointLightShadowFaceSize, asset::texture::Format::Depth32, asset::texture::Usage::Read_RenderTarget);
            for (size_t face = 0; face < PointLightShadowFaceCount; ++face)
            {
                frameBuffers[face] = renderer->CreateFrameBuffer(asset::texture::Format::None,
                                                                 asset::texture::Format::None,
                                                                 math::IntVec2(PointLightShadowFaceSize),
                                                                 light.shadowMap,
                                                                 face);
            }
        }
        scene.lights.pointLights.push_back(light);
    }

    static void AddComponent(SceneBuilder& builder, ecs::Component* component, const ecs::components::TransformComponent& transform)
    {
        const auto id = component->GetStaticComponentId();
        auto& lights = builder.scene.lights;

        if (id == ecs::components::MeshComponent::GetComponentId())
        {
            AddMesh(builder, *static_cast<ecs::components::MeshComponent*>(component), transform.worldTransform);
        }
        else if (id == ecs::components::SkinnedMeshComponent::GetComponentId())
        {
            AddMesh(builder, *static_cast<ecs::components::SkinnedMeshComponent*>(component), transform.worldTransform);
        }
        else if (!builder.useSceneLights)
        {
            return;
        }
        else if (id == components::DirLightComponent::GetComponentId())
        {
            DirLight light = util::CreateDirLight(*static_cast<components::DirLightComponent*>(component), transform);
            if (light.castShadow)
            {
                light.shadowMap = CreateShadowMap(util::DirLightShadowSize);
            }
            lights.dirLights.push_back(light);
        }
        else if (id == components::PointLightComponent::GetComponentId())
        {
            AddPointLight(builder.scene, util::CreatePointLight(*static_cast<components::PointLightComponent*>(component), transform));
        }
        else if (id == components::SpotLightComponent::GetComponentId())
        {
            SpotLight light = util::CreateSpotLight(*static_cast<components::SpotLightComponent*>(component), transform);
            if (light.castShadow)
            {
                light.shadowMap = CreateShadowMap(SpotLightShadowSize);
            }
            lights.spotLights.push_back(light);
        }
        else if (id == components::RectLightComponent::GetComponentId())
        {
            RectLight light = util::CreateRectLight(*static_cast<components::RectLightComponent*>(component), transform);
            if (light.castShadow)
            {
                light.shadowMap = CreateShadowMap(RectLightShadowSize);
            }
            lights.rectLights.push_back(light);
        }
    }

    template <typename TEntity>
    static ecs::components::TransformComponent* FindTransform(const TEntity& entity)
    {
        for (auto* component : entity.components)
        {
            if (component->GetStaticComponentId() == ecs::components::TransformComponent::GetComponentId())
            {
                return static_cast<ecs::components::TransformComponent*>(component);
            }
        }
        return nullptr;
    }

    template <typename TEntity>
    static void AddEntities(SceneBuilder& builder, const std::vector<TEntity>& entities, const ecs::ScenePrefabData* instance)
    {
        std::unordered_map<uint64_t, const TEntity*> byId = {};
        std::unordered_set<uint64_t> children = {};
        for (const auto& entity : entities)
        {
            byId[entity.entity] = &entity;
            children.insert(entity.children.begin(), entity.children.end());
        }

        for (const auto& root : entities)
        {
            if (children.contains(root.entity))
            {
                continue;
            }

            math::Mat4 rootWorld(1.f);
            std::vector<std::pair<const TEntity*, bool>> pending = { { &root, true } };
            while (!pending.empty())
            {
                const auto [entity, isRoot] = pending.back();
                pending.pop_back();

                if (const auto* source = FindTransform(*entity))
                {
                    ecs::components::TransformComponent transform = *source;
                    const bool isPrefabRoot = instance && std::ranges::any_of(entity->components, [](const ecs::Component* component)
                    {
                        return component->GetStaticComponentId() == ecs::components::RootComponent::GetComponentId();
                    });
                    if (isPrefabRoot)
                    {
                        transform.pos = instance->pos;
                        transform.rot = instance->rot;
                        transform.scale = instance->scale;
                    }
                    transform.transform = ecs::util::BuildLocalTransform(transform);
                    // RootTransformSystem composes every descendant directly onto the root, so match that.
                    transform.worldTransform = isRoot ? transform.transform : rootWorld * transform.transform;
                    if (isRoot)
                    {
                        rootWorld = transform.worldTransform;
                    }

                    for (auto* component : entity->components)
                    {
                        AddComponent(builder, component, transform);
                    }
                }

                for (const auto child : entity->children)
                {
                    if (const auto it = byId.find(child); it != byId.end())
                    {
                        pending.emplace_back(it->second, false);
                    }
                }
            }
        }
    }

    PreviewScene CreatePrefabPreviewScene(const ecs::Prefab& prefab, std::vector<std::string>& outDependencies)
    {
        SceneBuilder builder = { .dependencies = outDependencies };
        AddEntities(builder, prefab.m_Entities, nullptr);

        if (!builder.scene.meshes.empty())
        {
            const float radius = std::max(math::Magnitude(builder.boundsMax - builder.boundsMin) / 2.f, 0.001f);
            FrameCamera(builder.scene, (builder.boundsMin + builder.boundsMax) / 2.f, radius, math::Vec3(1.f, 0.7f, 1.f));
        }

        return builder.scene;
    }

    PreviewScene CreateScenePreviewScene(const std::string& scenePath, std::vector<std::string>& outDependencies)
    {
        const auto db = asset::binary::Database::Load(scenePath, true);
        ecs::SceneSaveData data = {};
        reflect::DeserialiseType<ecs::SceneSaveData>(db, data);

        SceneBuilder builder = { .dependencies = outDependencies };
        builder.useSceneLights = true;
        AddEntities(builder, data.m_Entities, nullptr);

        for (const auto& instance : data.m_Prefabs)
        {
            if (!instance.prefab.IsSet())
            {
                continue;
            }
            AddDependency(builder, instance.prefab.GetAssetPath());
            const auto prefab = asset::AssetManager::Get()->GetAsset<ecs::Prefab>(instance.prefab.GetAssetPath());
            AddEntities(builder, prefab->m_Entities, &instance);
        }

        for (auto& entity : data.m_Entities)
        {
            for (auto* component : entity.components)
            {
                delete component;
            }
        }

        const math::Vec3& pos = data.m_EditorCameraPos;
        const math::Vec3& rot = data.m_EditorCameraRot;
        const math::Vec3 forward(std::cos(rot.x) * std::sin(rot.y), std::sin(rot.x), std::cos(rot.x) * std::cos(rot.y));
        const float yaw = rot.y - std::numbers::pi_v<float> / 2.f;
        const math::Vec3 right(std::sin(yaw), 0.f, std::cos(yaw));

        builder.scene.camera.pos = pos;
        builder.scene.camera.view = math::LookAt(pos, pos + forward, math::Cross(right, forward));
        builder.scene.camera.proj = math::Perspective(math::Radians(45.f), 1.f, 0.1f, 100.f);
        builder.scene.clearColour = { 0.1f, 0.1f, 0.1f, 1.f };

        return builder.scene;
    }

    static float GetParticleSnapshotTime(const particles::ParticleSystem& system)
    {
        float longest = 0.f;
        bool looping = false;
        for (const auto& emitter : system.m_Emitters)
        {
            if (emitter.enabled)
            {
                longest = std::max(longest, emitter.startDelay + emitter.lifetimeMax);
                looping |= emitter.looping;
            }
        }
        return std::clamp(looping ? longest : longest * 0.15f, 0.1f, 3.f);
    }

    PreviewScene CreateParticlePreviewScene(const particles::ParticleSystem& system, std::vector<std::string>& outDependencies)
    {
        constexpr float timeStep = 1.f / 60.f;
        const int steps = static_cast<int>(std::ceil(GetParticleSnapshotTime(system) / timeStep));

        std::vector<particles::EmitterState> states(system.m_Emitters.size());
        std::vector<std::pair<math::Vec3, float>> bounds = {};
        math::Vec3 centre = {};
        for (size_t i = 0; i < system.m_Emitters.size(); ++i)
        {
            const auto& emitter = system.m_Emitters[i];
            if (!emitter.enabled)
            {
                continue;
            }

            outDependencies.push_back(particles::util::GetTexturePath(emitter));
            for (int step = 0; step < steps; ++step)
            {
                particles::util::SimulateEmitter(emitter, states[i], math::Mat4(1.f), timeStep);
            }

            for (const auto& particle : states[i].particles)
            {
                const float size = std::lerp(emitter.startSize, emitter.endSize, particle.age / particle.lifetime);
                bounds.emplace_back(particle.pos, size * particle.sizeScale / 2.f);
                centre += particle.pos;
            }
        }

        PreviewScene scene = {};
        if (bounds.empty())
        {
            return scene;
        }
        centre /= static_cast<float>(bounds.size());

        std::vector<float> extents = {};
        extents.reserve(bounds.size());
        for (const auto& [pos, halfSize] : bounds)
        {
            extents.push_back(math::Magnitude(pos - centre) + halfSize);
        }
        std::ranges::sort(extents);
        const float radius = std::max(extents[(extents.size() - 1) * 9 / 10], 0.05f);
        FrameCamera(scene, centre, radius, math::Vec3(1.f, 0.7f, 1.f));

        std::vector<particles::util::ParticleRef> particleRefs = {};
        for (size_t i = 0; i < system.m_Emitters.size(); ++i)
        {
            for (const auto& particle : states[i].particles)
            {
                particleRefs.push_back({ .emitter = &system.m_Emitters[i], .particle = &particle });
            }
        }

        auto* renderer = Renderer::Get<Renderer>();
        const auto batch = particles::util::BuildParticleBatch(particleRefs, scene.camera.view);
        const auto vertexBuffer = renderer->CreateVertexBuffer(batch.mesh);
        const auto indexBuffer = renderer->CreateIndexBuffer(batch.mesh);
        for (const auto& run : batch.runs)
        {
            PreviewMesh previewMesh = {};
            previewMesh.vertexBuffer = vertexBuffer;
            previewMesh.indexBuffer = indexBuffer;
            previewMesh.indexRange = run.range;
            previewMesh.materialInstance = particles::util::CreateParticleMaterial(particles::util::GetTexturePath(*run.emitter));
            scene.meshes.push_back(previewMesh);
        }

        return scene;
    }

    PreviewScene CreateModelPreviewScene(asset::Model& model)
    {
        PreviewScene scene = {};
        const auto& mesh = model.GetMesh();
        if (mesh.vertices.empty())
        {
            return scene;
        }

        FrameMesh(scene, mesh);
        scene.meshes.push_back(CreatePreviewMesh(mesh, std::make_shared<MaterialInstance>(asset::AssetReference<Material>(GreyMaterial))));
        return scene;
    }

    PreviewScene CreateSkinnedModelPreviewScene(asset::SkinnedModel& model)
    {
        PreviewScene scene = {};
        const auto& mesh = model.GetMesh();
        if (mesh.vertices.empty())
        {
            return scene;
        }

        FrameMesh(scene, mesh);
        auto previewMesh = CreatePreviewMesh(mesh, std::make_shared<MaterialInstance>(asset::AssetReference<Material>(SkinnedGreyMaterial)));
        animation::util::EvaluatePose(model.GetBones(), {}, previewMesh.boneMatrices);
        scene.meshes.push_back(previewMesh);
        return scene;
    }

    std::optional<PreviewScene> CreateMaterialPreviewScene(const std::shared_ptr<MaterialInstance>& materialInstance)
    {
        if (!materialInstance || !materialInstance->GetMaterial())
        {
            return std::nullopt;
        }

        auto& material = *materialInstance->GetMaterial();
        const bool skinned = util::MaterialUsesSkinning(material);
        if (!CanRenderOnSphere(material, skinned))
        {
            return std::nullopt;
        }

        PreviewScene scene = {};
        FrameCamera(scene, math::Vec3(0.f, 0.f, 0.f), 1.f, math::Vec3(0.f, 0.f, 1.f));

        const auto sphere = CreateSphereMesh();
        if (skinned)
        {
            auto mesh = CreatePreviewMesh(sphere, materialInstance);
            mesh.boneMatrices = { math::Mat4(1.f) };
            scene.meshes.push_back(mesh);
        }
        else
        {
            scene.meshes.push_back(CreatePreviewMesh(static_cast<const asset::StaticMesh&>(sphere), materialInstance));
        }

        return scene;
    }

    PreviewScene CreateNodeGraphPreviewScene(ui::components::NodeGraphComponent& graph, const math::IntVec2& size)
    {
        PreviewScene scene = {};
        scene.clearColour = { 0.11f, 0.11f, 0.12f, 1.f };

        const float contentScale = Application::Get()->GetWindow()->GetContentScale();
        graph.zoom = 1.f / contentScale;
        graph.pan = {};
        const auto unscaled = ui::util::GetNodeGraphMetrics(graph);
        if (!unscaled || graph.nodes.empty())
        {
            return scene;
        }

        math::Vec2 min = { std::numeric_limits<float>::max(), std::numeric_limits<float>::max() };
        math::Vec2 max = { std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest() };
        const auto cached = ui::util::CacheNodeGraphLayout(graph, *unscaled);
        for (const auto& node : graph.nodes)
        {
            const auto position = ui::util::GetNodeGraphNodePosition(graph, cached, node);
            const auto nodeSize = ui::util::GetNodeGraphNodeSize(graph, cached, node);
            min = { std::min(min.x, position.x), std::min(min.y, position.y) };
            max = { std::max(max.x, position.x + nodeSize.x), std::max(max.y, position.y + nodeSize.y) };
        }

        constexpr float margin = 12.f;
        const float zoom = std::min((static_cast<float>(size.x) - margin * 2.f) / (max.x - min.x),
                                    (static_cast<float>(size.y) - margin * 2.f) / (max.y - min.y));
        graph.zoom = zoom / contentScale;
        graph.pan = {
            std::round((static_cast<float>(size.x) - (max.x - min.x) * zoom) / 2.f - min.x * zoom),
            std::round((static_cast<float>(size.y) - (max.y - min.y) * zoom) / 2.f - min.y * zoom)
        };
        const auto metrics = ui::util::GetNodeGraphMetrics(graph);
        ui::util::BuildNodeGraphMeshes(graph, *metrics, size);

        math::Vec2 pos = {};
        math::Vec2 screenSize = { static_cast<float>(size.x), static_cast<float>(size.y) };
        for (const auto& layer : graph.layers)
        {
            if (!layer.visible)
            {
                continue;
            }

            PreviewMesh mesh = {};
            mesh.isUI = true;
            mesh.vertexBuffer = layer.vertBuffer;
            mesh.indexBuffer = layer.indexBuffer;
            mesh.materialInstance = ui::util::CreateNodeGraphMaterial(graph, layer.isText, metrics->pixelSize);
            mesh.materialInstance->SetUniform("pos", 1, &pos);
            mesh.materialInstance->SetUniform("screenSize", 1, &screenSize);
            math::Vec4 colour = layer.colour;
            if (layer.isText)
            {
                math::Vec3 textColour = { colour.x, colour.y, colour.z };
                mesh.materialInstance->SetUniform("textColour", 1, &textColour);
            }
            else
            {
                mesh.materialInstance->SetUniform("uniform_color", 1, &colour);
            }
            scene.meshes.push_back(mesh);
        }

        return scene;
    }

    PreviewScene CreateCodeEditorPreviewScene(ui::components::CodeEditorComponent& editor, const math::IntVec2& size)
    {
        PreviewScene scene = {};
        scene.clearColour = { 0.11f, 0.11f, 0.12f, 1.f };

        const float contentScale = Application::Get()->GetWindow()->GetContentScale();
        constexpr int minPixelSize = 6;
        constexpr int maxPixelSize = 14;

        size_t longestLine = 0;
        for (const auto& line : editor.lines)
        {
            longestLine = std::max(longestLine, line.size());
        }

        std::optional<ui::util::CodeEditorMetrics> metrics = {};
        for (int pixelSize = maxPixelSize; pixelSize >= minPixelSize; --pixelSize)
        {
            editor.fontSize = static_cast<int>(std::ceil(static_cast<float>(pixelSize) / contentScale));
            metrics = ui::util::GetCodeEditorMetrics(editor);
            if (!metrics ||
                (metrics->gutterWidth + static_cast<float>(longestLine + 1) * metrics->advance <= static_cast<float>(size.x) &&
                 static_cast<float>(editor.lines.size() + 1) * metrics->lineHeight <= static_cast<float>(size.y)))
            {
                break;
            }
        }
        if (!metrics)
        {
            return scene;
        }

        ui::util::BuildCodeEditorMeshes(editor, *metrics, { .topLeft = { 0, 0 }, .size = size });

        math::Vec2 pos = {};
        math::Vec2 screenSize = { static_cast<float>(size.x), static_cast<float>(size.y) };
        for (const auto& layer : editor.layers)
        {
            if (!layer.visible)
            {
                continue;
            }

            PreviewMesh mesh = {};
            mesh.isUI = true;
            mesh.vertexBuffer = layer.vertBuffer;
            mesh.indexBuffer = layer.indexBuffer;
            mesh.materialInstance = ui::util::CreateCodeEditorMaterial(editor, layer.isText, metrics->pixelSize);
            mesh.materialInstance->SetUniform("pos", 1, &pos);
            mesh.materialInstance->SetUniform("screenSize", 1, &screenSize);
            math::Vec4 colour = layer.colour;
            if (layer.isText)
            {
                math::Vec3 textColour = { colour.x, colour.y, colour.z };
                mesh.materialInstance->SetUniform("textColour", 1, &textColour);
            }
            else
            {
                mesh.materialInstance->SetUniform("uniform_color", 1, &colour);
            }
            scene.meshes.push_back(mesh);
        }

        return scene;
    }

    PreviewScene CreateTexturePreviewScene(const std::shared_ptr<asset::Texture>& texture)
    {
        const float width = static_cast<float>(texture->GetWidth());
        const float height = static_cast<float>(texture->GetHeight());
        const float halfWidth = width / std::max(width, height);
        const float halfHeight = height / std::max(width, height);

        asset::StaticMesh quad = {};
        quad.vertices = {
            { -halfWidth, halfHeight, 0.f },
            { -halfWidth, -halfHeight, 0.f },
            { halfWidth, -halfHeight, 0.f },
            { halfWidth, halfHeight, 0.f }
        };
        quad.uvs = { { 0.f, 0.f }, { 0.f, 1.f }, { 1.f, 1.f }, { 1.f, 0.f } };
        quad.normals.resize(4, math::Vec3(0.f, 0.f, 1.f));
        quad.indices = { 0, 1, 2, 0, 2, 3 };

        const auto materialInstance = std::make_shared<MaterialInstance>(asset::AssetReference<Material>(TextureMaterial));
        materialInstance->SetUniform("Texture", 1, &texture);

        PreviewScene scene = {};
        const float distance = 1.f / std::tan(PreviewFov / 2.f);
        scene.camera.pos = math::Vec3(0.f, 0.f, distance);
        scene.camera.view = math::LookAt(scene.camera.pos, math::Vec3(0.f, 0.f, 0.f), math::Vec3(0.f, 1.f, 0.f));
        scene.camera.proj = math::Perspective(PreviewFov, 1.f, distance * 0.5f, distance * 2.f);
        scene.meshes.push_back(CreatePreviewMesh(quad, materialInstance));
        return scene;
    }
}
