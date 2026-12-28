#include "NodeGraphRenderSystem.h"

#include "NodeGraphSystem.h"
#include "engine/Application.h"
#include "engine/asset/AssetManager.h"
#include "engine/asset/builder/FontBlueprint.h"
#include "engine/profiling/Profiler.h"
#include "engine/render/Material.h"
#include "engine/render/RenderCommand.h"
#include "engine/render/Renderer.h"
#include "engine/ui/components/NodeGraphComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/singleton_components/UIRenderComponent.h"
#include "engine/ui/util/MeshUtil.h"
#include "engine/ui/util/NodeGraphLayout.h"
#include "platform/IWindow.h"

namespace se::ui::systems
{
    using components::CodeDrawLayer;
    using components::NodeGraphComponent;
    using components::NodeGraphDrag;
    using components::NodeGraphNode;
    using util::NodeGraphMetrics;

    struct NodeGraphCanvas
    {
        std::vector<CodeDrawLayer> previous = {};
        std::vector<CodeDrawLayer> layers = {};
        std::vector<asset::StaticMesh> meshes = {};
        std::vector<uint32_t> indexOffsets = {};
    };

    static size_t GetLayer(NodeGraphCanvas& canvas, const math::Vec4& colour, const bool isText)
    {
        if (canvas.layers.empty() || canvas.layers.back().isText != isText || canvas.layers.back().colour != colour)
        {
            CodeDrawLayer layer = {};
            layer.colour = colour;
            layer.isText = isText;
            const size_t index = canvas.layers.size();
            if (index < canvas.previous.size() && canvas.previous[index].isText == isText)
            {
                layer.material = canvas.previous[index].material;
            }
            canvas.layers.push_back(layer);
            canvas.meshes.emplace_back();
            canvas.indexOffsets.push_back(0);
        }
        return canvas.layers.size() - 1;
    }

    static void AddQuad(NodeGraphCanvas& canvas, const math::Vec4& colour,
                        const math::Vec2& bottomLeft, const math::Vec2& bottomRight, const math::Vec2& topRight, const math::Vec2& topLeft)
    {
        auto& mesh = canvas.meshes[GetLayer(canvas, colour, false)];
        const auto offset = static_cast<uint32_t>(mesh.vertices.size());
        for (const auto& point : { bottomLeft, bottomRight, topRight, topLeft })
        {
            mesh.vertices.push_back({ point.x, point.y, 0 });
        }
        mesh.indices.insert(mesh.indices.end(), { offset + 1, offset + 3, offset, offset + 3, offset + 1, offset + 2 });
        mesh.uvs.insert(mesh.uvs.end(), { { 0.f, 0.f }, { 1.f, 0.f }, { 1.f, 1.f }, { 0.f, 1.f } });
    }

    static void AddRect(NodeGraphCanvas& canvas, const math::Vec4& colour, const float left, const float top, const float right, const float bottom)
    {
        AddQuad(canvas, colour, { left, bottom }, { right, bottom }, { right, top }, { left, top });
    }

    static void AddPin(NodeGraphCanvas& canvas, const math::Vec4& colour, const math::Vec2& centre, const float radius)
    {
        AddQuad(canvas, colour, { centre.x - radius, centre.y }, { centre.x, centre.y + radius },
                { centre.x + radius, centre.y }, { centre.x, centre.y - radius });
    }

    static void AddCurve(NodeGraphCanvas& canvas, const math::Vec4& colour, const math::Vec2& from, const math::Vec2& to, const float unit)
    {
        constexpr int segments = 24;
        const float tangent = std::max((to.x >= from.x ? 10.f : 40.f) * unit, std::abs(to.x - from.x) * 0.5f);
        const float halfWidth = 1.25f * unit;
        const auto point = [&](const float t)
        {
            const float u = 1.f - t;
            const float a = u * u * u, b = 3.f * u * u * t, c = 3.f * u * t * t, d = t * t * t;
            return math::Vec2(a * from.x + b * (from.x + tangent) + c * (to.x - tangent) + d * to.x,
                              (a + b) * from.y + (c + d) * to.y);
        };

        auto previous = point(0.f);
        for (int i = 1; i <= segments; ++i)
        {
            const auto next = point(static_cast<float>(i) / segments);
            const math::Vec2 direction = { next.x - previous.x, next.y - previous.y };
            const float length = std::sqrt(direction.x * direction.x + direction.y * direction.y);
            if (length > 0.f)
            {
                const math::Vec2 normal = { -direction.y / length * halfWidth, direction.x / length * halfWidth };
                AddQuad(canvas, colour,
                        { previous.x + normal.x, previous.y + normal.y }, { next.x + normal.x, next.y + normal.y },
                        { next.x - normal.x, next.y - normal.y }, { previous.x - normal.x, previous.y - normal.y });
            }
            previous = next;
        }
    }

    static void AddText(NodeGraphCanvas& canvas, const NodeGraphComponent& graph, const NodeGraphMetrics& metrics,
                        const math::Vec4& colour, const std::string& text, float x, const float centreY)
    {
        const auto font = graph.font.GetAsset();
        const float baseline = centreY - metrics.lineHeight * 0.5f + font->GetAscent(metrics.textSize);
        const size_t layer = GetLayer(canvas, colour, true);
        for (const char c : text)
        {
            if (c != ' ')
            {
                std::optional<math::Vec2> snap = {};
                util::CreateCharMesh(font->GetCharData(c, metrics.pixelSize),
                                     math::IntVec2(static_cast<int>(std::round(x)), static_cast<int>(std::round(baseline))),
                                     canvas.meshes[layer], canvas.indexOffsets[layer], metrics.pixelSize, metrics.scale, snap);
            }
            x += metrics.advance;
        }
    }

    static void AddNode(NodeGraphCanvas& canvas, const NodeGraphComponent& graph, const NodeGraphMetrics& metrics, const NodeGraphNode& node)
    {
        const math::Vec4 text = { 0.9f, 0.9f, 0.9f, 1.f };
        const math::Vec4 dim = { 0.65f, 0.67f, 0.7f, 1.f };
        const auto position = util::GetNodeGraphNodePosition(graph, metrics, node);
        const auto size = util::GetNodeGraphNodeSize(metrics, node);
        const float right = position.x + size.x;
        const float bottom = position.y + size.y;
        const float padding = 9.f * metrics.unit;

        const float border = (graph.selected == node.id ? 2.f : 1.f) * metrics.unit;
        const math::Vec4 borderColour = graph.selected == node.id ? math::Vec4(1.f, 0.7f, 0.2f, 1.f) : math::Vec4(0.05f, 0.05f, 0.05f, 1.f);
        AddRect(canvas, borderColour, position.x - border, position.y - border, right + border, bottom + border);
        AddRect(canvas, { 0.2f, 0.2f, 0.22f, 1.f }, position.x, position.y, right, bottom);
        AddRect(canvas, node.colour, position.x, position.y, right, position.y + metrics.headerHeight);

        const auto rowCentre = [&](const size_t row)
        {
            return position.y + metrics.headerHeight + (static_cast<float>(row) + 0.5f) * metrics.rowHeight;
        };
        for (size_t i = 0; i < node.fields.size(); ++i)
        {
            const float half = metrics.rowHeight * 0.5f - 2.f * metrics.unit;
            const bool editing = graph.editNode == node.id && graph.editField == static_cast<int>(i);
            const math::Vec4 background = editing ? math::Vec4(0.15f, 0.31f, 0.47f, 1.f)
                : node.fields[i].editable ? math::Vec4(0.1f, 0.1f, 0.11f, 1.f)
                : math::Vec4(0.3f, 0.3f, 0.33f, 1.f);
            AddRect(canvas, background, position.x + 5.f * metrics.unit, rowCentre(i) - half, right - 5.f * metrics.unit, rowCentre(i) + half);
        }

        const math::Vec4 pinColour = { 0.55f, 0.8f, 0.55f, 1.f };
        for (const bool output : { false, true })
        {
            const auto& pins = output ? node.outputs : node.inputs;
            for (int i = 0; i < static_cast<int>(pins.size()); ++i)
            {
                AddPin(canvas, pinColour, util::GetNodeGraphPinPosition(graph, metrics, node, i, output), 6.f * metrics.unit);
            }
        }

        AddText(canvas, graph, metrics, text, node.title, position.x + padding, position.y + metrics.headerHeight * 0.5f);
        for (size_t i = 0; i < node.fields.size(); ++i)
        {
            const auto& field = node.fields[i];
            const bool editing = graph.editNode == node.id && graph.editField == static_cast<int>(i);
            const auto value = editing ? graph.editText + "_" : field.value;
            AddText(canvas, graph, metrics, text, field.label.empty() ? value : field.label + ": " + value, position.x + padding, rowCentre(i));
        }
        for (size_t i = 0; i < node.inputs.size(); ++i)
        {
            AddText(canvas, graph, metrics, dim, node.inputs[i], position.x + padding, rowCentre(node.fields.size() + i));
        }
        for (size_t i = 0; i < node.outputs.size(); ++i)
        {
            const float width = static_cast<float>(node.outputs[i].size()) * metrics.advance;
            AddText(canvas, graph, metrics, dim, node.outputs[i], right - padding - width, rowCentre(node.fields.size() + i));
        }
    }

    static void BuildMeshes(NodeGraphComponent& graph, const NodeGraphMetrics& metrics, const Rect& rect)
    {
        NodeGraphCanvas canvas = {};
        canvas.previous = graph.layers;

        const float width = static_cast<float>(rect.size.x);
        const float height = static_cast<float>(rect.size.y);
        AddRect(canvas, { 0.11f, 0.11f, 0.12f, 1.f }, 0.f, 0.f, width, height);

        const float spacing = std::round(24.f * metrics.unit);
        const math::Vec4 gridColour = { 0.15f, 0.15f, 0.17f, 1.f };
        const auto gridStart = [spacing](const float pan) { return std::fmod(std::fmod(pan, spacing) + spacing, spacing); };
        for (float x = gridStart(graph.pan.x); x < width; x += spacing)
        {
            AddRect(canvas, gridColour, x, 0.f, x + 1.f, height);
        }
        for (float y = gridStart(graph.pan.y); y < height; y += spacing)
        {
            AddRect(canvas, gridColour, 0.f, y, width, y + 1.f);
        }

        const auto pinPosition = [&](const int id, const std::string& pin, const bool output) -> std::optional<math::Vec2>
        {
            const auto node = std::ranges::find(graph.nodes, id, &NodeGraphNode::id);
            if (node == graph.nodes.end())
            {
                return std::nullopt;
            }
            const auto& pins = output ? node->outputs : node->inputs;
            const auto it = std::ranges::find(pins, pin);
            if (it == pins.end())
            {
                return std::nullopt;
            }
            return util::GetNodeGraphPinPosition(graph, metrics, *node, static_cast<int>(it - pins.begin()), output);
        };

        const math::Vec4 linkColour = { 0.75f, 0.75f, 0.78f, 1.f };
        for (const auto& link : graph.links)
        {
            const auto from = pinPosition(link.fromNode, link.fromPin, true);
            const auto to = pinPosition(link.toNode, link.toPin, false);
            if (from && to)
            {
                AddCurve(canvas, linkColour, *from, *to, metrics.unit);
            }
        }

        for (const auto& node : graph.nodes)
        {
            AddNode(canvas, graph, metrics, node);
        }

        if (graph.drag == NodeGraphDrag::Link)
        {
            if (const auto pin = pinPosition(graph.linkNode, graph.linkPin, graph.linkFromOutput))
            {
                const auto from = graph.linkFromOutput ? *pin : graph.mouse;
                const auto to = graph.linkFromOutput ? graph.mouse : *pin;
                AddCurve(canvas, { 1.f, 0.7f, 0.2f, 1.f }, from, to, metrics.unit);
            }
        }

        auto* renderer = render::Renderer::Get<render::Renderer>();
        for (size_t i = 0; i < canvas.layers.size(); ++i)
        {
            auto& layer = canvas.layers[i];
            layer.visible = !canvas.meshes[i].vertices.empty();
            if (layer.visible)
            {
                layer.vertBuffer = renderer->CreateVertexBuffer(canvas.meshes[i]);
                layer.indexBuffer = renderer->CreateIndexBuffer(canvas.meshes[i]);
            }
        }
        graph.layers = std::move(canvas.layers);
    }

    static void CreateMaterial(CodeDrawLayer& layer, const NodeGraphComponent& graph, const int pixelSize)
    {
        auto* assetManager = asset::AssetManager::Get();
        const char* path = !layer.isText ? "/engine_assets/materials/editor_runtime_flat_color.sass"
            : pixelSize <= asset::builder::FontBlueprint::BitmapCutoffSize ? "/engine_assets/materials/text_bitmap.sass"
            : "/engine_assets/materials/text_sdf.sass";
        layer.material = std::make_shared<render::MaterialInstance>(assetManager->GetAsset<render::Material>(path));
        if (layer.isText)
        {
            auto texture = graph.font.GetAsset()->GetTextureAsset(pixelSize);
            layer.material->SetUniform("Texture", 1, &texture);
        }
    }

    ecs::SystemDeclaration NodeGraphRenderSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("Node Graph Render System")
                    .WithComponent<components::NodeGraphComponent>()
                    .WithComponent<const components::RectTransformComponent>()
                    .WithComponent<const components::WidgetComponent>()
                    .WithSingletonComponent<singleton_components::UIRenderComponent>()
                    .WithDependency<NodeGraphSystem>();
    }

    void NodeGraphRenderSystem::OnRender(const ecs::QueryResults& results)
    {
        SPARK_PROFILE_BEGIN_BLOCK("NodeGraphRenderSystem::OnRender");

        auto* renderer = render::Renderer::Get<render::Renderer>();
        const auto* window = Application::Get()->GetWindow();
        math::Vec2 windowSize = { static_cast<float>(window->GetWidth()), static_cast<float>(window->GetHeight()) };

        ecs::ForEachArcheType(results, ecs::UpdateMode::SingleThreaded, false, [renderer, &windowSize](const ecs::SystemUpdateData& updateData)
        {
            const auto& entities = updateData.GetEntities();
            auto* graphs = updateData.GetComponentArray<components::NodeGraphComponent>();
            const auto* transforms = updateData.GetComponentArray<const components::RectTransformComponent>();
            const auto* widgets = updateData.GetComponentArray<const components::WidgetComponent>();
            auto* renderComp = updateData.GetSingletonComponent<singleton_components::UIRenderComponent>();

            for (size_t i = 0; i < entities.size(); ++i)
            {
                const auto& entity = entities[i];
                auto& graph = graphs[i];
                const auto& transform = transforms[i];
                const auto& widget = widgets[i];

                const auto metrics = util::GetNodeGraphMetrics(graph);
                if (!metrics || widget.visibility != Visibility::Visible || widget.parentVisibility != Visibility::Visible ||
                    transform.rect.size.x <= 0 || transform.rect.size.y <= 0)
                {
                    continue;
                }

                if (graph.meshDirty || graph.lastRect.size != transform.rect.size)
                {
                    BuildMeshes(graph, *metrics, transform.rect);
                    graph.meshDirty = false;
                    graph.lastRect = transform.rect;
                }

                const UILayerKey key(transform.layer, ecs::IsEditorEntity(entity));
                renderComp->mutex.lock();
                renderComp->entityPreRenderCommands[entity].push_back(
                    UIRenderCommand(renderer->AllocRenderCommand<render::commands::PushScissor>(transform.rect), key));

                math::Vec2 pos = transform.rect.topLeft;
                for (auto& layer : graph.layers)
                {
                    if (!layer.visible)
                    {
                        continue;
                    }
                    if (!layer.material)
                    {
                        CreateMaterial(layer, graph, metrics->pixelSize);
                    }

                    layer.material->SetUniform("pos", 1, &pos);
                    layer.material->SetUniform("screenSize", 1, &windowSize);
                    if (layer.isText)
                    {
                        math::Vec3 colour = { layer.colour.x, layer.colour.y, layer.colour.z };
                        layer.material->SetUniform("textColour", 1, &colour);
                    }
                    else
                    {
                        layer.material->SetUniform("uniform_color", 1, &layer.colour);
                    }

                    const auto command = renderer->AllocRenderCommand<render::commands::SubmitUI>(layer.material, layer.vertBuffer, layer.indexBuffer);
                    renderComp->entityRenderCommands[entity].push_back(UIRenderCommand(command, key));
                }

                renderComp->entityPostRenderCommands[entity].push_back(
                    UIRenderCommand(renderer->AllocRenderCommand<render::commands::PopScissor>(), key));
                renderComp->mutex.unlock();
            }
        });
    }
}
