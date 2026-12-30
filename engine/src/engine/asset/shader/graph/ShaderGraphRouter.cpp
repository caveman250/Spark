#include "ShaderGraphRouter.h"

#if SPARK_EDITOR

#include "ShaderGraphNodes.h"
#include "engine/ui/util/NodeGraphLayout.h"

#include <queue>

namespace se::asset::shader::graph
{
    using Kind = ShaderGraphNodeKind;
    using Container = ui::util::NodeGraphContainer;

    static constexpr float HeaderHeight = 24.f;
    static constexpr float RowHeight = 22.f;
    static constexpr float CharacterWidth = 8.f;
    static constexpr float RerouteHalfWidth = 14.f;
    static constexpr float RerouteHalfHeight = 8.f;
    static constexpr float Clearance = 16.f;
    static constexpr float KnotSpacing = 14.f;
    static constexpr float KnotCost = 120.f;
    static constexpr float SearchMargin = 400.f;
    static constexpr int CurveSegments = 24;
    static constexpr int MaxCurveChecks = 20000;
    static constexpr float LongSpan = 700.f;
    static constexpr float LaneSpacing = 26.f;
    static constexpr float RiserSpacing = 18.f;
    static constexpr float DropSpacing = 14.f;
    static constexpr float LoopLaneTop = 14.f;

    struct RouteRect
    {
        float left = 0.f;
        float top = 0.f;
        float right = 0.f;
        float bottom = 0.f;
    };

    struct RoutePoint
    {
        math::Vec2 position = {};
        int reroute = 0;
    };

    static size_t FieldRows(const ShaderGraphNode& node)
    {
        return node.kind == Kind::Constant ? 1 : 0;
    }

    math::Vec2 EstimateShaderNodeSize(const ShaderGraphNode& node, const bool statements)
    {
        if (node.kind == Kind::Reroute)
        {
            return { RerouteHalfWidth * 2.f, RerouteHalfHeight * 2.f };
        }

        const auto inputs = GetInputPins(node, statements);
        const auto outputs = GetOutputPins(node, statements);
        std::vector<size_t> labels = {};
        for (const auto& pin : outputs)
        {
            labels.push_back(pin.size());
        }
        if (node.kind == Kind::FunctionEntry)
        {
            const auto parameters = GetParameters(node);
            for (size_t i = 0; i < parameters.size() && i + 1 < labels.size(); ++i)
            {
                labels[i + 1] = parameters[i].type.size() + parameters[i].name.size() + 1;
            }
        }

        size_t characters = std::max<size_t>(GetNodeTitle(node).size(), node.kind == Kind::Variable ? 15 : 0);
        const size_t rows = std::max(inputs.size(), outputs.size());
        for (size_t i = 0; i < rows; ++i)
        {
            const size_t input = i < inputs.size() ? inputs[i].size() : 0;
            const size_t output = i < labels.size() ? labels[i] : 0;
            characters = std::max(characters, input + output + 4);
        }
        if (node.kind == Kind::Constant)
        {
            characters = std::max<size_t>(characters, node.name == "vec4" ? 24 : node.name == "vec3" ? 18 : 12);
        }

        return { std::max(130.f, static_cast<float>(characters + 2) * CharacterWidth),
                 HeaderHeight + static_cast<float>(rows + FieldRows(node)) * RowHeight + 4.f };
    }

    static const ShaderGraphNode* FindNode(const ShaderGraph& graph, const int id)
    {
        const auto it = std::ranges::find(graph.nodes, id, &ShaderGraphNode::id);
        return it == graph.nodes.end() ? nullptr : &*it;
    }

    static float GetContainerColumn(const ShaderGraphNode& node, const bool statements)
    {
        size_t characters = 0;
        for (const auto& pin : GetInputPins(node, statements))
        {
            characters = std::max(characters, pin.size());
        }
        return std::max(Container::PinColumn, static_cast<float>(characters + 3) * CharacterWidth);
    }

    math::Vec2 GetShaderSectionSize(const ShaderGraph& graph, const ShaderGraphNode& container, const std::string& section,
                                    const bool statements)
    {
        const float height = section == "false" ? container.elseHeight : container.height;
        math::Vec2 size = { std::max(Container::MinWidth, container.width), std::max(Container::MinHeight, height) };
        for (const auto& child : graph.nodes)
        {
            if (child.parent != container.id || child.kind == Kind::Reroute)
            {
                continue;
            }
            const auto childSize = GetShaderNodeSize(graph, child, statements);
            size.x = std::max(size.x, child.position.x + childSize.x + Container::Padding);
            if (child.section != section)
            {
                continue;
            }
            size.y = std::max(size.y, child.position.y + childSize.y + Container::Padding);
        }
        return size;
    }

    math::Vec2 GetShaderNodeSize(const ShaderGraph& graph, const ShaderGraphNode& node, const bool statements)
    {
        const auto sections = GetSectionPins(node);
        if (sections.empty())
        {
            return EstimateShaderNodeSize(node, statements);
        }
        float width = 0.f;
        float height = Container::HeaderHeight + 4.f;
        for (size_t i = 0; i < sections.size(); ++i)
        {
            const auto size = GetShaderSectionSize(graph, node, sections[i], statements);
            width = std::max(width, size.x);
            height += size.y + (i > 0 ? Container::SectionGap : 0.f);
        }
        return { GetContainerColumn(node, statements) + width + Container::ExitColumn, height };
    }

    math::Vec2 GetShaderNodePosition(const ShaderGraph& graph, const ShaderGraphNode& node, const bool statements)
    {
        const auto* parent = node.parent != 0 ? FindNode(graph, node.parent) : nullptr;
        if (!parent)
        {
            return node.position;
        }
        const auto origin = GetShaderSectionOrigin(graph, *parent, node.section, statements);
        return { origin.x + node.position.x, origin.y + node.position.y };
    }

    math::Vec2 GetShaderSectionOrigin(const ShaderGraph& graph, const ShaderGraphNode& container, const std::string& section,
                                      const bool statements)
    {
        const auto position = GetShaderNodePosition(graph, container, statements);
        float y = position.y + Container::HeaderHeight;
        for (const auto& pin : GetSectionPins(container))
        {
            if (pin == section)
            {
                break;
            }
            y += GetShaderSectionSize(graph, container, pin, statements).y + Container::SectionGap;
        }
        return { position.x + GetContainerColumn(container, statements), y };
    }

    static bool SegmentHits(const math::Vec2& from, const math::Vec2& to, const RouteRect& rect)
    {
        float enter = 0.f;
        float leave = 1.f;
        const auto clip = [&enter, &leave](const float delta, const float distance)
        {
            if (delta == 0.f)
            {
                return distance >= 0.f;
            }
            const float t = distance / delta;
            if (delta < 0.f)
            {
                enter = std::max(enter, t);
            }
            else
            {
                leave = std::min(leave, t);
            }
            return enter <= leave;
        };
        const float dx = to.x - from.x;
        const float dy = to.y - from.y;
        return clip(-dx, from.x - rect.left) && clip(dx, rect.right - from.x) &&
            clip(-dy, from.y - rect.top) && clip(dy, rect.bottom - from.y);
    }

    static bool IsCurveClear(const math::Vec2& from, const math::Vec2& to, const bool fromReroute, const bool toReroute,
                             const std::vector<RouteRect>& rects)
    {
        const float reach = std::max(40.f, std::abs(to.x - from.x) * 0.5f);
        const RouteRect bounds = { std::min(from.x, to.x) - reach, std::min(from.y, to.y),
                                   std::max(from.x, to.x) + reach, std::max(from.y, to.y) };

        std::array<math::Vec2, CurveSegments + 1> points = {};
        bool sampled = false;
        for (const auto& rect : rects)
        {
            if (rect.left > bounds.right || rect.right < bounds.left || rect.top > bounds.bottom || rect.bottom < bounds.top)
            {
                continue;
            }
            if (!sampled)
            {
                for (int i = 0; i <= CurveSegments; ++i)
                {
                    points[i] = ui::util::GetNodeGraphCurvePoint(from, to, 1.f, static_cast<float>(i) / CurveSegments,
                                                                 fromReroute, toReroute);
                }
                sampled = true;
            }
            for (int i = 0; i < CurveSegments; ++i)
            {
                if (SegmentHits(points[i], points[i + 1], rect))
                {
                    return false;
                }
            }
        }
        return true;
    }

    static std::vector<RoutePoint> FindRoute(const math::Vec2& from, const math::Vec2& to, const std::vector<RouteRect>& rects,
                                             const std::vector<RoutePoint>& waypoints, const bool startReroute = false)
    {
        std::vector<RoutePoint> points = { { from }, { to } };
        points.insert(points.end(), waypoints.begin(), waypoints.end());

        const auto distance = [](const math::Vec2& a, const math::Vec2& b) { return std::hypot(a.x - b.x, a.y - b.y); };
        struct Step
        {
            float estimate = 0.f;
            float cost = 0.f;
            int point = 0;
            int parent = -1;

            bool operator>(const Step& other) const { return estimate > other.estimate; }
        };
        std::vector<int> parents(points.size(), -1);
        std::vector<bool> closed(points.size(), false);
        std::priority_queue<Step, std::vector<Step>, std::greater<>> open = {};
        open.push({});
        int checks = 0;
        while (!open.empty() && checks < MaxCurveChecks)
        {
            const Step current = open.top();
            open.pop();
            if (closed[current.point])
            {
                continue;
            }
            if (current.parent >= 0)
            {
                ++checks;
                if (!IsCurveClear(points[current.parent].position, points[current.point].position, current.parent != 0 || startReroute,
                                  current.point != 1, rects))
                {
                    continue;
                }
            }
            closed[current.point] = true;
            parents[current.point] = current.parent;
            if (current.point == 1)
            {
                break;
            }

            for (int next = 1; next < static_cast<int>(points.size()); ++next)
            {
                if (closed[next] || (to.x >= from.x && points[next].position.x < points[current.point].position.x))
                {
                    continue;
                }
                const float knot = next == 1 ? 0.f : points[next].reroute != 0 ? KnotCost * 0.25f : KnotCost;
                const float cost = current.cost + distance(points[current.point].position, points[next].position) + knot;
                open.push({ cost + distance(points[next].position, to), cost, next, current.point });
            }
        }

        std::vector<RoutePoint> route = {};
        for (int i = parents[1]; i > 0; i = parents[i])
        {
            route.insert(route.begin(), points[i]);
        }
        return route;
    }

    struct RouteFrames
    {
        std::map<int, RouteRect> nodes = {};
        std::map<std::pair<int, std::string>, math::Vec2> starts = {};
        std::map<int, std::pair<int, int>> wires = {};
    };

    static void RouteFunction(ShaderGraph& graph, const std::string& function, const bool statements, RouteFrames& frames)
    {
        const auto isLong = [&graph, &function](const ShaderGraphLink& link)
        {
            const auto from = std::ranges::find(graph.nodes, link.fromNode, &ShaderGraphNode::id);
            const auto to = std::ranges::find(graph.nodes, link.toNode, &ShaderGraphNode::id);
            return from != graph.nodes.end() && to != graph.nodes.end() && from->function == function && to->function == function &&
                link.toPin != "in" && to->position.x - from->position.x > LongSpan;
        };
        for (auto& node : graph.nodes)
        {
            if (node.function != function || (node.kind != Kind::Entry && node.kind != Kind::FunctionEntry))
            {
                continue;
            }
            std::set<std::string> pins = {};
            for (const auto& link : graph.links)
            {
                if (link.fromNode == node.id && isLong(link))
                {
                    pins.insert(link.fromPin);
                }
            }
            node.position.x -= RiserSpacing * static_cast<float>(pins.size());
        }

        std::map<int, const ShaderGraphNode*> nodes = {};
        std::map<int, RouteRect> bounds = {};
        int nextId = 0;
        for (const auto& node : graph.nodes)
        {
            nextId = std::max(nextId, node.id);
            if (node.function != function)
            {
                continue;
            }
            nodes[node.id] = &node;
            const auto& frame = frames.nodes.at(node.id);
            if (GetSectionPins(node).empty())
            {
                bounds[node.id] = { node.position.x, node.position.y, node.position.x + (frame.right - frame.left),
                                    node.position.y + (frame.bottom - frame.top) };
            }
        }

        std::vector<RouteRect> rects = {};
        for (const auto& [key, start] : frames.starts)
        {
            if (nodes.contains(key.first) && std::ranges::contains(GetSectionPins(*nodes.at(key.first)), key.second))
            {
                const bool first = key.second == GetSectionPins(*nodes.at(key.first)).front();
                const float data = first ? static_cast<float>(GetSectionDataPins(*nodes.at(key.first)).size()) * RowHeight : 0.f;
                const float right = start.x;
                const float top = start.y - Container::StartHeight * 0.5f;
                bounds[-static_cast<int>(bounds.size()) - 1] = { right - Container::StartWidth, top, right, top + Container::StartHeight + data };
            }
        }
        for (const auto& rect : bounds | std::views::values)
        {
            rects.push_back({ rect.left + 2.f, rect.top + 2.f, rect.right - 2.f, rect.bottom - 2.f });
        }
        const auto blocked = [&bounds](const math::Vec2& point)
        {
            return std::ranges::any_of(bounds | std::views::values, [&point](const RouteRect& rect)
            {
                constexpr float margin = Clearance * 0.5f;
                return point.x > rect.left - margin && point.x < rect.right + margin &&
                    point.y > rect.top - margin && point.y < rect.bottom + margin;
            });
        };

        const auto pinPosition = [&](const int id, const std::string& pin, const bool output) -> std::optional<math::Vec2>
        {
            const auto& node = *nodes.at(id);
            if (const auto start = frames.starts.find({ id, pin }); output && start != frames.starts.end())
            {
                return start->second;
            }
            const bool container = !GetSectionPins(node).empty();
            auto rect = bounds.contains(id) ? bounds.at(id) : frames.nodes.at(id);
            const auto pins = output && container ? std::vector<std::string>{ "then" }
                : output ? GetOutputPins(node, statements) : GetInputPins(node, statements);
            const auto it = std::ranges::find(pins, pin);
            if (it == pins.end())
            {
                return std::nullopt;
            }
            const auto row = static_cast<float>(FieldRows(node) + (it - pins.begin()));
            return math::Vec2(output ? rect.right : rect.left, rect.top + HeaderHeight + (row + 0.5f) * RowHeight);
        };

        struct Wire
        {
            size_t link = 0;
            math::Vec2 from = {};
            math::Vec2 to = {};
        };
        const auto isLoopIndex = [&nodes](const ShaderGraphLink& link)
        {
            const auto from = nodes.find(link.fromNode);
            return from != nodes.end() && std::ranges::contains(GetSectionDataPins(*from->second), link.fromPin);
        };
        std::map<std::pair<int, std::string>, int> uses = {};
        for (const auto& link : graph.links)
        {
            if (isLoopIndex(link))
            {
                uses[{ link.fromNode, link.fromPin }]++;
            }
        }
        const auto isBundled = [&](const ShaderGraphLink& link)
        {
            return isLong(link) || (isLoopIndex(link) && uses.at({ link.fromNode, link.fromPin }) > 1);
        };

        std::vector<Wire> wires = {};
        for (size_t i = 0; i < graph.links.size(); ++i)
        {
            const auto& link = graph.links[i];
            if (!nodes.contains(link.fromNode) || !nodes.contains(link.toNode))
            {
                continue;
            }
            const auto from = pinPosition(link.fromNode, link.fromPin, true);
            const auto to = pinPosition(link.toNode, link.toPin, false);
            const bool fromReroute = nodes[link.fromNode]->kind == Kind::Reroute;
            const bool toReroute = nodes[link.toNode]->kind == Kind::Reroute;
            if (from && to && (isBundled(link) || !IsCurveClear(*from, *to, fromReroute, toReroute, rects)))
            {
                wires.push_back({ i, *from, *to });
            }
        }
        std::ranges::stable_sort(wires, {}, [](const Wire& wire) { return std::hypot(wire.to.x - wire.from.x, wire.to.y - wire.from.y); });

        struct Knot
        {
            int id = 0;
            math::Vec2 position = {};
            std::pair<int, std::string> source = {};
        };
        std::vector<Knot> knots = {};
        std::map<std::pair<int, std::string>, float> lanes = {};
        float laneTop = std::numeric_limits<float>::max();
        for (const auto& [id, rect] : frames.nodes)
        {
            if (nodes.contains(id))
            {
                laneTop = std::min(laneTop, rect.top);
            }
        }
        std::vector<ShaderGraphNode> added = {};
        std::vector<ShaderGraphLink> links = {};
        int consumer = 0;
        const auto addReroute = [&](const math::Vec2& position, const std::pair<int, std::string>& source,
                                    const std::pair<int, std::string>& previous) -> std::pair<int, std::string>
        {
            ShaderGraphNode node = {};
            node.id = ++nextId;
            node.kind = Kind::Reroute;
            node.function = function;
            node.position = { position.x - RerouteHalfWidth, position.y - RerouteHalfHeight };
            added.push_back(node);
            knots.push_back({ node.id, position, source });

            ShaderGraphLink link = {};
            link.fromNode = previous.first;
            link.fromPin = previous.second;
            link.toNode = node.id;
            link.toPin = "value";
            links.push_back(link);
            frames.wires[node.id] = { source.first, consumer };
            return { node.id, "value" };
        };
        const auto cornersAround = [&](const math::Vec2& from, const math::Vec2& to)
        {
            std::vector<RoutePoint> waypoints = {};
            for (const auto& rect : bounds | std::views::values)
            {
                if (rect.left > std::max(from.x, to.x) + SearchMargin || rect.right < std::min(from.x, to.x) - SearchMargin ||
                    rect.top > std::max(from.y, to.y) + SearchMargin || rect.bottom < std::min(from.y, to.y) - SearchMargin)
                {
                    continue;
                }
                for (const float x : { rect.left - Clearance, rect.right + Clearance })
                {
                    for (const float y : { rect.top - Clearance, rect.bottom + Clearance })
                    {
                        if (!blocked({ x, y }))
                        {
                            waypoints.push_back({ { x, y } });
                        }
                    }
                }
            }
            return waypoints;
        };

        struct Trunk
        {
            std::pair<int, std::string> source = {};
            math::Vec2 from = {};
            std::vector<Wire> wires = {};
        };
        std::vector<Trunk> trunks = {};
        for (const auto& wire : wires)
        {
            const auto& link = graph.links[wire.link];
            if (!isBundled(link))
            {
                continue;
            }
            const std::pair<int, std::string> source = { link.fromNode, link.fromPin };
            auto trunk = std::ranges::find(trunks, source, &Trunk::source);
            if (trunk == trunks.end())
            {
                trunk = trunks.insert(trunks.end(), { source, wire.from });
            }
            trunk->wires.push_back(wire);
        }
        std::ranges::sort(trunks, {}, [](const Trunk& trunk) { return std::pair(trunk.from.x, trunk.from.y); });

        std::set<size_t> routed = {};
        std::map<int, int> risers = {};
        const auto isLoopTrunk = [&nodes](const Trunk& trunk)
        {
            return std::ranges::contains(GetSectionDataPins(*nodes.at(trunk.source.first)), trunk.source.second);
        };
        const size_t outer = trunks.size() - static_cast<size_t>(std::ranges::count_if(trunks, isLoopTrunk));
        size_t stacked = 0;
        for (size_t i = 0; i < trunks.size(); ++i)
        {
            auto& trunk = trunks[i];
            const float sectionTop = trunk.from.y - Container::StartTop - Container::StartHeight - RowHeight * 0.5f;
            const float lane = isLoopTrunk(trunk)
                ? sectionTop + LoopLaneTop
                : laneTop - Clearance * 2.f - LaneSpacing * static_cast<float>(outer - 1 - stacked++);
            const float riser = trunk.from.x + Clearance + RiserSpacing * static_cast<float>(risers[trunk.source.first]++);

            const auto dropX = [&](const Wire& wire)
            {
                const auto& link = graph.links[wire.link];
                const auto pins = GetInputPins(*nodes.at(link.toNode), statements);
                const auto row = std::ranges::find(pins, link.toPin) - pins.begin();
                return wire.to.x - Clearance - DropSpacing * static_cast<float>(row) - static_cast<float>(i % 4) * 3.f;
            };
            std::ranges::stable_sort(trunk.wires, {}, dropX);

            consumer = graph.links[trunk.wires.front().link].toNode;
            auto tail = addReroute({ riser, lane }, trunk.source, trunk.source);
            float tailX = riser;
            for (const auto& wire : trunk.wires)
            {
                consumer = graph.links[wire.link].toNode;
                const float x = std::max(dropX(wire), riser);
                if (x - tailX > RerouteHalfWidth * 2.f)
                {
                    tail = addReroute({ x, lane }, trunk.source, tail);
                    tailX = x;
                }

                const math::Vec2 tap = { tailX, lane };
                auto previous = tail;
                if (!IsCurveClear(tap, wire.to, true, false, rects))
                {
                    for (const auto& point : FindRoute(tap, wire.to, rects, cornersAround(tap, wire.to), true))
                    {
                        previous = addReroute(point.position, trunk.source, previous);
                    }
                }
                graph.links[wire.link].fromNode = previous.first;
                graph.links[wire.link].fromPin = previous.second;
                routed.insert(wire.link);
            }
        }
        laneTop -= Clearance * 2.f + LaneSpacing * static_cast<float>(outer);

        for (const auto& wire : wires)
        {
            if (routed.contains(wire.link))
            {
                continue;
            }
            const std::pair<int, std::string> source = { graph.links[wire.link].fromNode, graph.links[wire.link].fromPin };
            const auto findRoute = [&](const bool alongLane)
            {
                const float left = std::min(wire.from.x, wire.to.x) - SearchMargin;
                const float right = std::max(wire.from.x, wire.to.x) + SearchMargin;
                const float top = std::min(wire.from.y, wire.to.y) - SearchMargin;
                const float bottom = std::max(wire.from.y, wire.to.y) + SearchMargin;
                const auto nearEnd = [&wire](const float x)
                {
                    return std::abs(x - wire.from.x) < SearchMargin || std::abs(x - wire.to.x) < SearchMargin;
                };
                const float lane = alongLane
                    ? lanes.try_emplace(source, laneTop - Clearance - KnotSpacing * static_cast<float>(lanes.size())).first->second
                    : 0.f;

                std::vector<RoutePoint> waypoints = {};
                for (const auto& knot : knots)
                {
                    if (knot.source == source)
                    {
                        waypoints.push_back({ knot.position, knot.id });
                    }
                }
                for (const auto& rect : bounds | std::views::values)
                {
                    const bool outside = alongLane
                        ? !nearEnd(rect.left) && !nearEnd(rect.right)
                        : rect.left > right || rect.right < left || rect.top > bottom || rect.bottom < top;
                    if (outside)
                    {
                        continue;
                    }
                    for (const float x : { rect.left - Clearance, rect.right + Clearance })
                    {
                        if (alongLane)
                        {
                            waypoints.push_back({ { x, lane } });
                        }
                        for (const bool above : { true, false })
                        {
                            math::Vec2 point = { x, above ? rect.top - Clearance : rect.bottom + Clearance };
                            const auto taken = [&knots, &source, &point]()
                            {
                                return std::ranges::any_of(knots, [&](const Knot& knot)
                                {
                                    return knot.source != source && std::abs(knot.position.x - point.x) < KnotSpacing &&
                                        std::abs(knot.position.y - point.y) < KnotSpacing;
                                });
                            };
                            while (taken())
                            {
                                point.y += above ? -KnotSpacing : KnotSpacing;
                            }
                            if (!blocked(point))
                            {
                                waypoints.push_back({ point });
                            }
                        }
                    }
                }
                return FindRoute(wire.from, wire.to, rects, waypoints);
            };

            auto route = findRoute(false);
            if (route.empty())
            {
                route = findRoute(true);
            }
            if (route.empty())
            {
                continue;
            }

            consumer = graph.links[wire.link].toNode;
            std::pair<int, std::string> previous = source;
            const auto shared = std::ranges::find_if(route.rbegin(), route.rend(), [](const RoutePoint& point) { return point.reroute != 0; });
            auto first = route.begin();
            if (shared != route.rend())
            {
                previous = { shared->reroute, "value" };
                first = shared.base();
            }
            for (auto point = first; point != route.end(); ++point)
            {
                previous = addReroute(point->position, source, previous);
            }
            graph.links[wire.link].fromNode = previous.first;
            graph.links[wire.link].fromPin = previous.second;
        }

        graph.nodes.insert(graph.nodes.end(), added.begin(), added.end());
        graph.links.insert(graph.links.end(), links.begin(), links.end());
    }

    static bool IsScopeVisible(const ShaderGraph& graph, const int parent, const std::string& section, const int node)
    {
        const auto* target = FindNode(graph, node);
        for (size_t i = 0; target && i <= graph.nodes.size(); ++i)
        {
            if (target->parent == parent && target->section == section)
            {
                return true;
            }
            target = FindNode(graph, target->parent);
        }
        return false;
    }

    std::map<int, std::string> ValidateShaderGraphScopes(const ShaderGraph& graph)
    {
        constexpr float tolerance = 2.f;
        std::map<int, std::string> errors = {};
        const auto within = [&graph](const int node, const int container)
        {
            const auto* current = FindNode(graph, node);
            for (size_t i = 0; current && i <= graph.nodes.size(); ++i)
            {
                if (current->id == container)
                {
                    return true;
                }
                current = FindNode(graph, current->parent);
            }
            return false;
        };

        const bool statements = HasStatements(graph);
        std::map<int, RouteRect> rects = {};
        std::vector<const ShaderGraphNode*> containers = {};
        for (const auto& node : graph.nodes)
        {
            if (node.kind == Kind::Reroute)
            {
                continue;
            }
            if (!GetSectionPins(node).empty())
            {
                containers.push_back(&node);
            }
        }
        if (containers.empty())
        {
            return errors;
        }
        for (const auto& node : graph.nodes)
        {
            if (node.kind != Kind::Reroute)
            {
                const auto position = GetShaderNodePosition(graph, node, statements);
                const auto size = GetShaderNodeSize(graph, node, statements);
                rects[node.id] = { position.x, position.y, position.x + size.x, position.y + size.y };
            }
        }

        for (const auto* container : containers)
        {
            const auto& outer = rects.at(container->id);
            for (const auto& node : graph.nodes)
            {
                if (node.kind == Kind::Reroute || node.function != container->function || within(node.id, container->id) ||
                    within(container->id, node.id))
                {
                    continue;
                }
                const auto& rect = rects.at(node.id);
                if (rect.left < outer.right - tolerance && outer.left < rect.right - tolerance && rect.top < outer.bottom - tolerance &&
                    outer.top < rect.bottom - tolerance)
                {
                    const auto message = std::format("{} overlaps {} without being inside it", GetNodeTitle(node), GetNodeTitle(*container));
                    errors.try_emplace(container->id, message);
                    errors.try_emplace(node.id, message);
                }
            }
        }

        for (const auto& link : CollapseReroutes(graph).links)
        {
            const auto* from = FindNode(graph, link.fromNode);
            const auto* to = FindNode(graph, link.toNode);
            if (!from || !to || from == to)
            {
                continue;
            }
            if (!GetSectionPins(*to).empty() && within(from->id, to->id))
            {
                errors[to->id] = std::format("{}: the {} pin is linked to a node inside it", GetNodeTitle(*to), link.toPin);
            }
            else if (std::ranges::contains(GetSectionDataPins(*from), link.fromPin) && !within(to->id, from->id))
            {
                errors[from->id] = std::format("{}: the {} pin is used outside the loop", GetNodeTitle(*from), link.fromPin);
                errors[to->id] = errors[from->id];
            }
            else if (link.fromPin == "then" && !GetSectionPins(*from).empty() && within(to->id, from->id))
            {
                errors[from->id] = std::format("{}: the then pin is linked to a node inside it", GetNodeTitle(*from));
            }
        }
        return errors;
    }

    void RouteShaderGraphLinks(ShaderGraph& graph)
    {
        const bool statements = HasStatements(graph);
        RouteFrames frames = {};
        struct Section
        {
            int node = 0;
            std::string pin = {};
            RouteRect rect = {};
        };
        std::vector<Section> sections = {};
        for (const auto& node : graph.nodes)
        {
            const auto position = GetShaderNodePosition(graph, node, statements);
            const auto size = GetShaderNodeSize(graph, node, statements);
            frames.nodes[node.id] = { position.x, position.y, position.x + size.x, position.y + size.y };
            for (const auto& pin : GetSectionPins(node))
            {
                const auto origin = GetShaderSectionOrigin(graph, node, pin, statements);
                const auto extent = GetShaderSectionSize(graph, node, pin, statements);
                frames.starts[{ node.id, pin }] = { origin.x + Container::StartLeft + Container::StartWidth,
                                                    origin.y + Container::StartTop + Container::StartHeight * 0.5f };
                sections.push_back({ node.id, pin, { origin.x, origin.y, origin.x + extent.x, origin.y + extent.y } });
            }
            const auto data = GetSectionDataPins(node);
            for (size_t i = 0; i < data.size(); ++i)
            {
                const auto origin = GetShaderSectionOrigin(graph, node, GetSectionPins(node).front(), statements);
                frames.starts[{ node.id, data[i] }] = { origin.x + Container::StartLeft + Container::StartWidth,
                                                        origin.y + Container::StartTop + Container::StartHeight +
                                                            (static_cast<float>(i) + 0.5f) * RowHeight };
            }
        }

        ShaderGraph world = graph;
        for (auto& node : world.nodes)
        {
            node.position = { frames.nodes[node.id].left, frames.nodes[node.id].top };
        }
        std::set<std::string> functions = {};
        for (const auto& node : graph.nodes)
        {
            functions.insert(node.function);
        }
        for (const auto& function : functions)
        {
            RouteFunction(world, function, statements, frames);
        }

        const auto within = [&graph](const int node, const int container)
        {
            const auto* current = FindNode(graph, node);
            for (size_t i = 0; current && i <= graph.nodes.size(); ++i)
            {
                if (current->id == container)
                {
                    return true;
                }
                current = FindNode(graph, current->parent);
            }
            return false;
        };
        const size_t existing = graph.nodes.size();
        for (size_t i = 0; i < existing; ++i)
        {
            const auto kind = graph.nodes[i].kind;
            if (graph.nodes[i].parent == 0 && (kind == Kind::Entry || kind == Kind::FunctionEntry))
            {
                graph.nodes[i].position = world.nodes[i].position;
            }
        }
        for (size_t i = existing; i < world.nodes.size(); ++i)
        {
            auto node = world.nodes[i];
            const auto [source, consumer] = frames.wires.at(node.id);
            const auto* origin = FindNode(graph, source);
            const bool fromLoop = origin && origin->kind == Kind::For;
            const math::Vec2 centre = { node.position.x + RerouteHalfWidth, node.position.y + RerouteHalfHeight };
            const Section* scope = nullptr;
            float area = std::numeric_limits<float>::max();
            for (const auto& section : sections)
            {
                const auto& rect = section.rect;
                const float size = (rect.right - rect.left) * (rect.bottom - rect.top);
                if (size < area && centre.x >= rect.left && centre.x < rect.right && centre.y >= rect.top && centre.y < rect.bottom &&
                    (fromLoop ? within(section.node, source) : IsScopeVisible(graph, section.node, section.pin, source)) &&
                    IsScopeVisible(graph, section.node, section.pin, consumer))
                {
                    scope = &section;
                    area = size;
                }
            }
            if (scope)
            {
                node.parent = scope->node;
                node.section = scope->pin;
                node.position = { node.position.x - scope->rect.left, node.position.y - scope->rect.top };
            }
            graph.nodes.push_back(node);
        }
        graph.links = world.links;
    }
}

#endif
