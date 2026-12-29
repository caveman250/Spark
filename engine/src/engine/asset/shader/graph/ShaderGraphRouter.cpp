#include "ShaderGraphRouter.h"

#if SPARK_EDITOR

#include "ShaderGraphNodes.h"
#include "engine/ui/util/NodeGraphLayout.h"

#include <queue>

namespace se::asset::shader::graph
{
    using Kind = ShaderGraphNodeKind;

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

    static void RouteFunction(ShaderGraph& graph, const std::string& function, const bool statements)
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
            const auto size = EstimateShaderNodeSize(node, statements);
            nodes[node.id] = &node;
            bounds[node.id] = { node.position.x, node.position.y, node.position.x + size.x, node.position.y + size.y };
        }

        std::vector<RouteRect> rects = {};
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
            const auto pins = output ? GetOutputPins(node, statements) : GetInputPins(node, statements);
            const auto it = std::ranges::find(pins, pin);
            if (it == pins.end())
            {
                return std::nullopt;
            }
            const auto row = static_cast<float>(FieldRows(node) + (it - pins.begin()));
            return math::Vec2(output ? bounds[id].right : bounds[id].left, bounds[id].top + HeaderHeight + (row + 0.5f) * RowHeight);
        };

        struct Wire
        {
            size_t link = 0;
            math::Vec2 from = {};
            math::Vec2 to = {};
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
            if (from && to && (isLong(link) || !IsCurveClear(*from, *to, fromReroute, toReroute, rects)))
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
        for (const auto& rect : bounds | std::views::values)
        {
            laneTop = std::min(laneTop, rect.top);
        }
        std::vector<ShaderGraphNode> added = {};
        std::vector<ShaderGraphLink> links = {};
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
            if (!isLong(link))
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
        for (size_t i = 0; i < trunks.size(); ++i)
        {
            auto& trunk = trunks[i];
            const float lane = laneTop - Clearance * 2.f - LaneSpacing * static_cast<float>(trunks.size() - 1 - i);
            const float riser = trunk.from.x + Clearance + RiserSpacing * static_cast<float>(risers[trunk.source.first]++);

            const auto dropX = [&](const Wire& wire)
            {
                const auto& link = graph.links[wire.link];
                const auto pins = GetInputPins(*nodes.at(link.toNode), statements);
                const auto row = std::ranges::find(pins, link.toPin) - pins.begin();
                return wire.to.x - Clearance - DropSpacing * static_cast<float>(row) - static_cast<float>(i % 4) * 3.f;
            };
            std::ranges::stable_sort(trunk.wires, {}, dropX);

            auto tail = addReroute({ riser, lane }, trunk.source, trunk.source);
            float tailX = riser;
            for (const auto& wire : trunk.wires)
            {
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
        laneTop -= Clearance * 2.f + LaneSpacing * static_cast<float>(trunks.size());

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

    void RouteShaderGraphLinks(ShaderGraph& graph)
    {
        const bool statements = HasStatements(graph);
        std::set<std::string> functions = {};
        for (const auto& node : graph.nodes)
        {
            functions.insert(node.function);
        }
        for (const auto& function : functions)
        {
            RouteFunction(graph, function, statements);
        }
    }
}

#endif
