#include "NodeGraphMesh.h"

#include "MeshUtil.h"
#include "engine/asset/AssetManager.h"
#include "engine/asset/builder/FontBlueprint.h"
#include "engine/render/Material.h"
#include "engine/render/Renderer.h"

#include <numeric>

namespace se::ui::util
{
    using components::CodeDrawLayer;
    using components::NodeGraphComponent;
    using components::NodeGraphDrag;
    using components::NodeGraphNode;

    struct NodeGraphCanvas
    {
        std::vector<CodeDrawLayer> previous = {};
        std::vector<CodeDrawLayer> layers = {};
        std::vector<asset::StaticMesh> meshes = {};
        std::vector<int> ranks = {};
        size_t batch = 0;
        int rank = 0;
    };

    struct NodeGraphRank
    {
        static constexpr int Border = 0;
        static constexpr int Body = 1;
        static constexpr int Header = 2;
        static constexpr int Inner = 3;
        static constexpr int Detail = 4;
        static constexpr int Text = 5;
    };

    static void EndBatch(NodeGraphCanvas& canvas)
    {
        std::vector<size_t> order(canvas.layers.size() - canvas.batch);
        std::iota(order.begin(), order.end(), canvas.batch);
        std::ranges::stable_sort(order, {}, [&canvas](const size_t index) { return canvas.ranks[index]; });

        std::vector<CodeDrawLayer> layers = {};
        std::vector<asset::StaticMesh> meshes = {};
        for (const size_t index : order)
        {
            layers.push_back(std::move(canvas.layers[index]));
            meshes.push_back(std::move(canvas.meshes[index]));
        }
        std::ranges::move(layers, canvas.layers.begin() + static_cast<std::ptrdiff_t>(canvas.batch));
        std::ranges::move(meshes, canvas.meshes.begin() + static_cast<std::ptrdiff_t>(canvas.batch));
        canvas.batch = canvas.layers.size();
        canvas.rank = 0;
    }

    static size_t GetLayer(NodeGraphCanvas& canvas, const math::Vec4& colour, const bool isText)
    {
        for (size_t i = canvas.batch; i < canvas.layers.size(); ++i)
        {
            if (canvas.ranks[i] == canvas.rank && canvas.layers[i].isText == isText && canvas.layers[i].colour == colour)
            {
                return i;
            }
        }

        CodeDrawLayer layer = {};
        layer.colour = colour;
        layer.isText = isText;
        canvas.layers.push_back(layer);
        canvas.meshes.emplace_back();
        canvas.ranks.push_back(canvas.rank);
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

    static void AddCurve(NodeGraphCanvas& canvas, const math::Vec4& colour, const math::Vec2& from, const math::Vec2& to, const float unit,
                         const bool fromReroute, const bool toReroute)
    {
        constexpr int segments = 24;
        const float halfWidth = std::max(0.75f, 1.25f * unit);
        const auto point = [&](const float t) { return util::GetNodeGraphCurvePoint(from, to, unit, t, fromReroute, toReroute); };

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
        canvas.rank = NodeGraphRank::Text;
        const size_t layer = GetLayer(canvas, colour, true);
        for (const char c : text)
        {
            if (c != ' ')
            {
                std::optional<math::Vec2> snap = {};
                auto indexOffset = static_cast<uint32_t>(canvas.meshes[layer].vertices.size());
                util::CreateCharMesh(font->GetCharData(c, metrics.pixelSize),
                                     math::IntVec2(static_cast<int>(std::round(x)), static_cast<int>(std::round(baseline))),
                                     canvas.meshes[layer], indexOffset, metrics.pixelSize, metrics.scale, snap);
            }
            x += metrics.advance;
        }
    }

    static void AddFrame(NodeGraphCanvas& canvas, const NodeGraphComponent& graph, const NodeGraphMetrics& metrics,
                         const NodeGraphNode& node, const math::Vec2& position, const math::Vec2& size)
    {
        const bool selected = graph.selected == node.id;
        const math::Vec4 red = { 0.9f, 0.15f, 0.15f, 1.f };
        const float border = (node.error ? 3.f : selected ? 2.f : 1.f) * metrics.unit;
        const math::Vec4 borderColour = node.error ? red : selected ? math::Vec4(1.f, 0.7f, 0.2f, 1.f) : math::Vec4(0.05f, 0.05f, 0.05f, 1.f);
        const float right = position.x + size.x;
        const float bottom = position.y + size.y;
        canvas.rank = NodeGraphRank::Border;
        AddRect(canvas, borderColour, position.x - border, position.y - border, right + border, bottom + border);
        canvas.rank = NodeGraphRank::Body;
        AddRect(canvas, { 0.2f, 0.2f, 0.22f, 1.f }, position.x, position.y, right, bottom);
        canvas.rank = NodeGraphRank::Header;
        AddRect(canvas, node.error ? math::Vec4(0.6f, 0.12f, 0.12f, 1.f) : node.colour, position.x, position.y, right,
                position.y + metrics.headerHeight);
    }

    static void AddContainer(NodeGraphCanvas& canvas, const NodeGraphComponent& graph, const NodeGraphMetrics& metrics,
                             const NodeGraphNode& node)
    {
        const math::Vec4 text = { 0.9f, 0.9f, 0.9f, 1.f };
        const auto position = util::GetNodeGraphNodePosition(graph, metrics, node);
        const auto size = util::GetNodeGraphNodeSize(graph, metrics, node);
        const float right = position.x + size.x;
        const float bottom = position.y + size.y;
        AddFrame(canvas, graph, metrics, node, position, size);
        AddText(canvas, graph, metrics, text, node.title, position.x + 9.f * metrics.unit, position.y + metrics.headerHeight * 0.5f);

        for (size_t i = 0; i < node.sectionPins.size(); ++i)
        {
            const auto origin = util::GetNodeGraphSectionOrigin(graph, metrics, node, i);
            const auto section = util::GetNodeGraphSectionSize(graph, metrics, node, i);
            canvas.rank = NodeGraphRank::Inner;
            AddRect(canvas, { 0.14f, 0.14f, 0.155f, 1.f }, origin.x, origin.y, origin.x + section.x, origin.y + section.y);

            const float left = origin.x + std::round(NodeGraphContainer::StartLeft * metrics.unit);
            const float top = origin.y + std::round(NodeGraphContainer::StartTop * metrics.unit);
            const float startRight = left + std::round(NodeGraphContainer::StartWidth * metrics.unit);
            const float startBottom = top + std::round(NodeGraphContainer::StartHeight * metrics.unit);
            const float dataBottom = startBottom + (i == 0 ? static_cast<float>(node.startOutputs.size()) * metrics.rowHeight : 0.f);
            canvas.rank = NodeGraphRank::Detail;
            if (dataBottom > startBottom)
            {
                AddRect(canvas, { 0.2f, 0.2f, 0.22f, 1.f }, left, startBottom, startRight, dataBottom);
            }
            AddRect(canvas, node.colour, left, top, startRight, startBottom);
            const auto& label = i < node.sectionLabels.size() ? node.sectionLabels[i] : node.sectionPins[i];
            AddText(canvas, graph, metrics, text, label, left + 9.f * metrics.unit, (top + startBottom) * 0.5f);
        }

        const math::Vec4 grip = { 0.55f, 0.57f, 0.6f, 1.f };
        canvas.rank = NodeGraphRank::Detail;
        for (int i = 1; i <= 3; ++i)
        {
            const float offset = static_cast<float>(i) * 4.f * metrics.unit;
            const float thickness = std::max(1.f, 1.5f * metrics.unit);
            AddQuad(canvas, grip, { right - offset - thickness, bottom }, { right - offset, bottom },
                    { right, bottom - offset }, { right, bottom - offset - thickness });
        }
    }

    static void AddContainerPins(NodeGraphCanvas& canvas, const NodeGraphComponent& graph, const NodeGraphMetrics& metrics,
                                 const NodeGraphNode& node)
    {
        const math::Vec4 dim = { 0.65f, 0.67f, 0.7f, 1.f };
        const math::Vec4 pinColour = { 0.55f, 0.8f, 0.55f, 1.f };
        const float padding = 9.f * metrics.unit;
        for (const auto& section : node.sectionPins)
        {
            if (const auto pin = util::FindNodeGraphPin(graph, metrics, node.id, section, true))
            {
                canvas.rank = NodeGraphRank::Detail;
                AddPin(canvas, pinColour, *pin, 6.f * metrics.unit);
            }
        }
        for (const auto& data : node.startOutputs)
        {
            if (const auto pin = util::FindNodeGraphPin(graph, metrics, node.id, data, true))
            {
                canvas.rank = NodeGraphRank::Detail;
                AddPin(canvas, pinColour, *pin, 6.f * metrics.unit);
                const float width = static_cast<float>(data.size()) * metrics.advance;
                AddText(canvas, graph, metrics, dim, data, pin->x - padding - width, pin->y);
            }
        }
        for (const bool output : { false, true })
        {
            const auto& pins = output ? node.outputs : node.inputs;
            for (int i = 0; i < static_cast<int>(pins.size()); ++i)
            {
                const auto pin = util::GetNodeGraphPinPosition(graph, metrics, node, i, output);
                canvas.rank = NodeGraphRank::Detail;
                AddPin(canvas, pinColour, pin, 6.f * metrics.unit);
                const float width = static_cast<float>(pins[i].size()) * metrics.advance;
                AddText(canvas, graph, metrics, dim, pins[i], output ? pin.x - padding - width : pin.x + padding, pin.y);
            }
        }
    }

    static void AddNode(NodeGraphCanvas& canvas, const NodeGraphComponent& graph, const NodeGraphMetrics& metrics, const NodeGraphNode& node)
    {
        const math::Vec4 text = { 0.9f, 0.9f, 0.9f, 1.f };
        const math::Vec4 dim = { 0.65f, 0.67f, 0.7f, 1.f };
        const auto position = util::GetNodeGraphNodePosition(graph, metrics, node);
        const auto size = util::GetNodeGraphNodeSize(graph, metrics, node);
        const float right = position.x + size.x;
        const float bottom = position.y + size.y;
        const float padding = 9.f * metrics.unit;

        if (node.reroute)
        {
            const auto centre = util::GetNodeGraphPinPosition(graph, metrics, node, 0, false);
            if (graph.selected == node.id)
            {
                canvas.rank = NodeGraphRank::Inner;
                AddPin(canvas, { 1.f, 0.7f, 0.2f, 1.f }, centre, 10.f * metrics.unit);
            }
            canvas.rank = NodeGraphRank::Detail;
            AddPin(canvas, { 0.55f, 0.8f, 0.55f, 1.f }, centre, 7.f * metrics.unit);
            return;
        }

        AddFrame(canvas, graph, metrics, node, position, size);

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
            canvas.rank = NodeGraphRank::Inner;
            AddRect(canvas, background, position.x + 5.f * metrics.unit, rowCentre(i) - half, right - 5.f * metrics.unit, rowCentre(i) + half);
        }

        const math::Vec4 pinColour = { 0.55f, 0.8f, 0.55f, 1.f };
        for (const bool output : { false, true })
        {
            const auto& pins = output ? node.outputs : node.inputs;
            for (int i = 0; i < static_cast<int>(pins.size()); ++i)
            {
                canvas.rank = NodeGraphRank::Detail;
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
            const auto& label = i < node.outputLabels.size() ? node.outputLabels[i] : node.outputs[i];
            const float width = static_cast<float>(label.size()) * metrics.advance;
            AddText(canvas, graph, metrics, dim, label, right - padding - width, rowCentre(node.fields.size() + i));
        }
    }

    void BuildNodeGraphMeshes(NodeGraphComponent& graph, const NodeGraphMetrics& source, const math::IntVec2& size)
    {
        const auto metrics = util::CacheNodeGraphLayout(graph, source);
        NodeGraphCanvas canvas = {};
        canvas.previous = graph.layers;

        const float width = static_cast<float>(size.x);
        const float height = static_cast<float>(size.y);
        const float margin = 16.f * metrics.unit;
        const auto onScreen = [width, height, margin](const float left, const float top, const float right, const float bottom)
        {
            return right >= -margin && left <= width + margin && bottom >= -margin && top <= height + margin;
        };
        const auto isVisible = [&](const NodeGraphNode& node)
        {
            const auto position = util::GetNodeGraphNodePosition(graph, metrics, node);
            const auto extent = util::GetNodeGraphNodeSize(graph, metrics, node);
            return onScreen(position.x, position.y, position.x + extent.x, position.y + extent.y);
        };
        AddRect(canvas, { 0.11f, 0.11f, 0.12f, 1.f }, 0.f, 0.f, width, height);

        const float spacing = std::max(4.f, std::round(24.f * metrics.unit));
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

        const auto isReroute = [&graph, &metrics](const int id)
        {
            const auto* node = util::FindNodeGraphNode(graph, metrics, id);
            return node && node->reroute;
        };
        EndBatch(canvas);

        const math::Vec4 linkColour = { 0.75f, 0.75f, 0.78f, 1.f };
        std::vector<const NodeGraphNode*> containers = {};
        for (const auto& node : graph.nodes)
        {
            if (!node.sectionPins.empty() && isVisible(node))
            {
                containers.push_back(&node);
            }
        }
        std::ranges::stable_sort(containers, {}, [&graph](const NodeGraphNode* node) { return util::GetNodeGraphDepth(graph, *node); });
        int depth = 0;
        for (const auto* node : containers)
        {
            if (const int next = util::GetNodeGraphDepth(graph, *node); next != depth)
            {
                EndBatch(canvas);
                depth = next;
            }
            AddContainer(canvas, graph, metrics, *node);
        }
        EndBatch(canvas);

        for (const auto& link : graph.links)
        {
            const auto from = util::FindNodeGraphPin(graph, metrics, link.fromNode, link.fromPin, true);
            const auto to = util::FindNodeGraphPin(graph, metrics, link.toNode, link.toPin, false);
            if (!from || !to)
            {
                continue;
            }
            const float reach = std::max(120.f * metrics.unit, std::abs(to->x - from->x) * 0.5f);
            if (onScreen(std::min(from->x, to->x) - reach, std::min(from->y, to->y),
                         std::max(from->x, to->x) + reach, std::max(from->y, to->y)))
            {
                AddCurve(canvas, linkColour, *from, *to, metrics.unit, isReroute(link.fromNode), isReroute(link.toNode));
            }
        }

        EndBatch(canvas);

        for (const auto* node : containers)
        {
            AddContainerPins(canvas, graph, metrics, *node);
        }
        EndBatch(canvas);

        const NodeGraphNode* selected = nullptr;
        for (const auto& node : graph.nodes)
        {
            if (!node.sectionPins.empty() || !isVisible(node))
            {
                continue;
            }
            if (node.id == graph.selected)
            {
                selected = &node;
                continue;
            }
            AddNode(canvas, graph, metrics, node);
        }
        EndBatch(canvas);
        if (selected)
        {
            AddNode(canvas, graph, metrics, *selected);
            EndBatch(canvas);
        }

        if (graph.drag == NodeGraphDrag::Link)
        {
            if (const auto pin = util::FindNodeGraphPin(graph, metrics, graph.linkNode, graph.linkPin, graph.linkFromOutput))
            {
                const auto from = graph.linkFromOutput ? *pin : graph.mouse;
                const auto to = graph.linkFromOutput ? graph.mouse : *pin;
                const bool reroute = isReroute(graph.linkNode);
                AddCurve(canvas, { 1.f, 0.7f, 0.2f, 1.f }, from, to, metrics.unit, reroute && graph.linkFromOutput,
                         reroute && !graph.linkFromOutput);
            }
        }

        EndBatch(canvas);

        auto* renderer = render::Renderer::Get<render::Renderer>();
        for (size_t i = 0; i < canvas.layers.size(); ++i)
        {
            auto& layer = canvas.layers[i];
            if (i < canvas.previous.size() && canvas.previous[i].isText == layer.isText)
            {
                layer.material = canvas.previous[i].material;
                layer.materialPixelSize = canvas.previous[i].materialPixelSize;
            }
            layer.visible = !canvas.meshes[i].vertices.empty();
            if (layer.visible)
            {
                layer.vertBuffer = renderer->CreateVertexBuffer(canvas.meshes[i]);
                layer.indexBuffer = renderer->CreateIndexBuffer(canvas.meshes[i]);
            }
        }
        graph.layers = std::move(canvas.layers);
    }

    std::shared_ptr<render::MaterialInstance> CreateNodeGraphMaterial(const NodeGraphComponent& graph, const bool isText, const int pixelSize)
    {
        const char* path = !isText ? "/engine_assets/materials/editor_runtime_flat_color.sass"
            : pixelSize <= asset::builder::FontBlueprint::BitmapCutoffSize ? "/engine_assets/materials/text_bitmap.sass"
            : "/engine_assets/materials/text_sdf.sass";
        auto material = std::make_shared<render::MaterialInstance>(asset::AssetManager::Get()->GetAsset<render::Material>(path));
        if (isText)
        {
            auto texture = graph.font.GetAsset()->GetTextureAsset(pixelSize);
            material->SetUniform("Texture", 1, &texture);
        }
        return material;
    }
}
