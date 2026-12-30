#include "ShaderGraphImporter.h"

#if SPARK_EDITOR

#include "ShaderGraphNodes.h"
#include "ShaderGraphRouter.h"
#include "engine/ui/util/NodeGraphLayout.h"
#include "engine/asset/shader/compiler/Lexer.h"
#include "engine/asset/shader/compiler/ShaderCompiler.h"

namespace se::asset::shader::graph
{
    using Kind = ShaderGraphNodeKind;

    static constexpr float ColumnSpacing = 60.f;
    static constexpr float RowSpacing = 24.f;

    struct ImportExpression
    {
        int node = 0;
        std::string pin = {};
    };

    struct ImportPort
    {
        std::string port = {};
        std::string type = {};
        std::string name = {};
        bool input = false;
    };

    struct ImportUniform
    {
        std::string type = {};
        std::string flags = {};
        std::string size = {};
    };

    struct Importer
    {
        std::vector<compiler::Token> tokens = {};
        size_t position = 0;
        ShaderGraph graph = {};
        std::string error = {};
        std::vector<ImportPort> ports = {};
        std::map<std::string, int> parameters = {};
        std::map<std::string, ImportUniform> uniforms = {};
        std::map<std::string, ImportUniform> settings = {};
        std::set<std::string> locals = {};
        int mainEntry = 0;
        int mainLast = 0;

        const std::string& Peek(const size_t offset = 0) const
        {
            static const std::string end = {};
            return position + offset < tokens.size() ? tokens[position + offset].value : end;
        }

        std::string Take()
        {
            const std::string ret = Peek();
            ++position;
            return ret;
        }

        bool Accept(const std::string& value)
        {
            if (Peek() != value)
            {
                return false;
            }
            ++position;
            return true;
        }

        void Expect(const std::string& value)
        {
            if (!Accept(value) && error.empty())
            {
                const auto line = position < tokens.size() ? tokens[position].line : 0;
                error = std::format("line {}: expected '{}' but found '{}'", line, value, Peek());
                position = tokens.size();
            }
        }

        bool Done() const { return position >= tokens.size() || !error.empty(); }

        int Add(const Kind kind, const std::string& name, std::vector<std::string> ports = {})
        {
            ShaderGraphNode node = {};
            node.id = static_cast<int>(graph.nodes.size()) + 1;
            node.kind = kind;
            node.name = name;
            node.ports = std::move(ports);
            graph.nodes.push_back(node);
            return node.id;
        }

        void Link(const int fromNode, const std::string& fromPin, const int toNode, const std::string& toPin)
        {
            ShaderGraphLink link = {};
            link.fromNode = fromNode;
            link.fromPin = fromPin;
            link.toNode = toNode;
            link.toPin = toPin;
            graph.links.push_back(link);
        }

        void Connect(const ImportExpression& expression, const int node, const std::string& pin)
        {
            if (expression.node != 0)
            {
                Link(expression.node, expression.pin, node, pin);
            }
        }

        ImportExpression Constant(const std::string& text)
        {
            const bool isInt = text.find('.') == std::string::npos;
            const int id = Add(Kind::Constant, isInt ? "int" : "float");
            graph.nodes.back().value = { std::stof(text), 0.f, 0.f, 0.f };
            return { id, "value" };
        }

        std::vector<ImportExpression> Arguments()
        {
            std::vector<ImportExpression> ret = {};
            Expect("(");
            while (!Done() && Peek() != ")")
            {
                ret.push_back(Expression());
                if (!Accept(","))
                {
                    break;
                }
            }
            Expect(")");
            return ret;
        }

        ImportExpression Call(const std::string& name)
        {
            const auto arguments = Arguments();
            const auto* function = FindFunctionDef(name);
            std::vector<std::string> pins = {};
            int id = 0;
            if (function && function->inputs.size() == arguments.size())
            {
                pins = function->inputs;
                id = Add(Kind::Function, name);
            }
            else
            {
                const auto entry = std::ranges::find_if(graph.nodes, [&name](const auto& node)
                {
                    return node.kind == Kind::FunctionEntry && node.name == name;
                });
                if (entry != graph.nodes.end() && GetParameters(*entry).size() == arguments.size())
                {
                    for (const auto& parameter : GetParameters(*entry))
                    {
                        pins.push_back(parameter.name);
                    }
                }
                else
                {
                    for (size_t i = 0; i < arguments.size(); ++i)
                    {
                        pins.push_back(std::format("a{}", i));
                    }
                }
                id = Add(Kind::Call, name, pins);
            }
            for (size_t i = 0; i < arguments.size(); ++i)
            {
                Connect(arguments[i], id, pins[i]);
            }
            return { id, "result" };
        }

        ImportExpression Uniform(const std::string& name)
        {
            const auto& uniform = uniforms.at(name);
            ImportExpression index = {};
            const bool indexed = !uniform.size.empty() && Accept("[");
            if (indexed)
            {
                index = Expression();
                Expect("]");
            }
            const int id = Add(Kind::Uniform, name, { uniform.type, uniform.flags, indexed ? uniform.size : "" });
            Connect(index, id, "index");
            return { id, "value" };
        }

        ImportExpression Texture(const std::string& function)
        {
            Expect("(");
            const std::string name = Take();
            const auto found = uniforms.find(name);
            if (found == uniforms.end())
            {
                error = std::format("'{}' is not a texture uniform", name);
                return {};
            }
            const auto uniform = found->second;
            ImportExpression index = {};
            if (Accept("["))
            {
                index = Expression();
                Expect("]");
            }
            Expect(",");
            const auto uv = Expression();
            ImportExpression compare = {};
            const bool isCompare = function != "texture";
            if (isCompare)
            {
                Expect(",");
                compare = Expression();
            }
            Expect(")");

            const int id = Add(isCompare ? Kind::TextureCompare : Kind::TextureSample, name,
                               { uniform.type, uniform.flags, index.node != 0 ? uniform.size : "" });
            Connect(index, id, "index");
            Connect(uv, id, "uv");
            Connect(compare, id, "compare");
            return { id, isCompare ? "value" : "rgba" };
        }

        ImportExpression Primary()
        {
            if (Accept("("))
            {
                const auto inner = Expression();
                Expect(")");
                return Postfix(inner);
            }
            if (Accept("-"))
            {
                const auto operand = Primary();
                const int id = Add(Kind::Operator, "-");
                Connect(operand, id, "b");
                return { id, "result" };
            }
            if (Done())
            {
                error = "Unexpected end of shader";
                return {};
            }

            const bool isNumber = tokens[position].type == compiler::TokenType::NumericLiteral;
            const std::string value = Take();
            if (isNumber)
            {
                Accept("f");
                return Constant(value);
            }
            if (value == "texture" || value == "textureCompare" || value == "textureCompareCube")
            {
                return Postfix(Texture(value));
            }
            if (Peek() == "(")
            {
                return Postfix(Call(value));
            }
            if (!locals.contains(value))
            {
                if (uniforms.contains(value))
                {
                    return Postfix(Uniform(value));
                }
                if (const auto setting = settings.find(value); setting != settings.end())
                {
                    return Postfix({ Add(Kind::Setting, value, { setting->second.type, setting->second.flags }), "value" });
                }
            }
            if (const auto parameter = parameters.find(value); parameter != parameters.end())
            {
                return Postfix({ parameter->second, value });
            }
            return Postfix({ Add(Kind::Variable, value), "value" });
        }

        ImportExpression Postfix(ImportExpression expression)
        {
            while (!Done())
            {
                if (Accept("["))
                {
                    const auto index = Expression();
                    Expect("]");
                    const int id = Add(Kind::Index, "");
                    Connect(expression, id, "array");
                    Connect(index, id, "index");
                    expression = { id, "value" };
                }
                else if (Accept("."))
                {
                    const std::string member = Take();
                    const bool sample = expression.pin == "rgba" && graph.nodes[expression.node - 1].kind == Kind::TextureSample;
                    if (sample && (member == "rgba" || member == "rgb" || member == "r" || member == "g" || member == "b" || member == "a"))
                    {
                        expression.pin = member;
                        continue;
                    }
                    const bool split = member == "x" || member == "y" || member == "z" || member == "w";
                    const int id = Add(split ? Kind::Split : Kind::Member, split ? "" : member);
                    Connect(expression, id, "value");
                    expression = { id, split ? member : "value" };
                }
                else
                {
                    break;
                }
            }
            return expression;
        }

        ImportExpression Expression(const int minimum = 0)
        {
            static const std::map<std::string, int> precedences = {
                { "||", 2 }, { "&&", 3 }, { "<", 4 }, { "<=", 4 }, { ">", 4 }, { ">=", 4 }, { "==", 4 },
                { "+", 5 }, { "-", 5 }, { "*", 6 }, { "/", 6 }
            };
            auto left = Primary();
            while (!Done())
            {
                const auto it = precedences.find(Peek());
                if (it == precedences.end() || it->second < minimum)
                {
                    break;
                }
                ++position;
                const auto right = Expression(it->second + 1);
                const int id = Add(Kind::Operator, it->first);
                Connect(left, id, "a");
                Connect(right, id, "b");
                left = { id, "result" };
            }
            return left;
        }

        int Declare()
        {
            const std::string type = Take();
            const std::string name = Take();
            locals.insert(name);
            ImportExpression value = {};
            if (Accept("="))
            {
                value = Expression();
            }
            Expect(";");
            const int id = AddDeclaration(type, name);
            Connect(value, id, "value");
            return id;
        }

        int AddDeclaration(const std::string& type, const std::string& name)
        {
            const int id = Add(Kind::Assign, "=", { name });
            graph.nodes.back().types = { "declare " + type };
            return id;
        }

        void Block(int previous, std::string pin)
        {
            Expect("{");
            while (!Done() && Peek() != "}")
            {
                const int statement = Statement();
                if (statement != 0)
                {
                    Link(previous, pin, statement, "in");
                    previous = statement;
                    pin = "then";
                }
            }
            Expect("}");
        }

        int Statement()
        {
            static const std::unordered_set<std::string> types = {
                "int", "float", "vec2", "vec3", "vec4", "ivec2", "ivec3", "ivec4", "mat3", "mat4"
            };
            static const std::unordered_set<std::string> assignments = { "=", "+=", "-=", "*=", "/=" };

            if (Accept(";"))
            {
                return 0;
            }
            if (Accept("if"))
            {
                Expect("(");
                const auto condition = Expression();
                Expect(")");
                const int id = Add(Kind::If, "");
                Connect(condition, id, "condition");
                Block(id, "true");
                if (Accept("else"))
                {
                    Block(id, "false");
                }
                return id;
            }
            if (Accept("for"))
            {
                Expect("(");
                const std::string type = Take();
                const std::string name = Take();
                locals.insert(name);
                Expect("=");
                const auto start = Expression();
                Expect(";");
                const size_t header = graph.nodes.size();
                static const std::unordered_set<std::string> comparisons = { "<", "<=", ">", ">=" };
                if (Peek() != name || !comparisons.contains(Peek(1)))
                {
                    error = std::format("A for loop condition must compare {} with a limit, such as {} < 4", name, name);
                    return 0;
                }
                Take();
                const std::string compare = Take();
                const auto end = Expression();
                Expect(";");
                Expect(name);
                const std::string op = Take();
                const auto step = Expression();
                Expect(")");
                const auto isIterator = [&name](const auto& node) { return node.kind == Kind::Variable && node.name == name; };
                if (std::any_of(graph.nodes.begin() + static_cast<std::ptrdiff_t>(header), graph.nodes.end(), isIterator))
                {
                    error = std::format("A for loop limit and step cannot use the loop variable {}", name);
                    return 0;
                }
                const int id = Add(Kind::For, name, { type, op, compare });
                Connect(start, id, "start");
                Connect(end, id, "end");
                Connect(step, id, "step");
                Block(id, "body");
                for (auto& link : graph.links)
                {
                    if (link.fromNode > id && isIterator(graph.nodes[link.fromNode - 1]))
                    {
                        link.fromNode = id;
                        link.fromPin = "index";
                    }
                }
                return id;
            }
            if (Accept("return"))
            {
                ImportExpression value = {};
                if (Peek() != ";")
                {
                    value = Expression();
                }
                Expect(";");
                const int id = Add(Kind::Return, "");
                Connect(value, id, "value");
                return id;
            }
            if (Peek() == "{")
            {
                const int id = Add(Kind::Scope, "");
                Block(id, "body");
                return id;
            }
            if (Accept("const"))
            {
                return Declare();
            }
            if (types.contains(Peek()) && Peek(1) != "(")
            {
                return Declare();
            }

            const auto target = Expression();
            if (assignments.contains(Peek()))
            {
                const std::string op = Take();
                const auto value = Expression();
                Expect(";");
                const int id = Add(Kind::Assign, op);
                Connect(target, id, "target");
                Connect(value, id, "value");
                return id;
            }
            Expect(";");
            const int id = Add(Kind::Evaluate, "");
            Connect(target, id, "value");
            return id;
        }

        void Port()
        {
            ImportPort port = {};
            Expect("port");
            Expect("(");
            port.port = Take();
            Expect(")");
            port.input = Take() == "in";
            port.type = Take();
            if (Accept("["))
            {
                port.type += "[" + Take() + "]";
                Expect("]");
            }
            port.name = Take();
            Expect(";");
            ports.push_back(std::move(port));
        }

        void Declaration()
        {
            const bool isUniform = Take() == "uniform";
            ImportUniform declaration = {};
            if (Peek() == "internal" || Peek() == "shared")
            {
                declaration.flags = Take();
            }
            declaration.type = Take();
            const std::string name = Take();
            if (Accept("["))
            {
                declaration.size = Take();
                Expect("]");
            }
            Expect(";");
            (isUniform ? uniforms : settings)[name] = declaration;
        }

        void Constant()
        {
            ShaderGraphConstant constant = {};
            constant.type = Take();
            constant.name = Take();
            Expect("=");

            std::string previous = {};
            bool previousNumber = false;
            bool unary = false;
            while (!Done() && Peek() != ";")
            {
                const bool number = tokens[position].type == compiler::TokenType::NumericLiteral;
                const std::string token = Take();
                if (previousNumber && token == "f")
                {
                    continue;
                }
                const bool tight = constant.value.empty() || token == ")" || token == "]" || token == "[" || token == "," ||
                    token == "." || previous == "(" || previous == "[" || previous == "." || unary ||
                    (token == "(" && std::isalnum(static_cast<unsigned char>(previous.front())));
                unary = token == "-" && (previous.empty() || previous == "(" || previous == "," || previous == "*" ||
                    previous == "/" || previous == "+" || previous == "-");
                constant.value += (tight ? "" : " ") + token;
                previous = token;
                previousNumber = number;
            }
            Expect(";");
            graph.constants.push_back(std::move(constant));
        }

        void Parse()
        {
            graph.stage = Take() == "SSL_VERTEX" ? ShaderType::Vertex : ShaderType::Fragment;
            while (!Done())
            {
                if (Accept(";"))
                {
                    continue;
                }
                if (Peek() == "port")
                {
                    Port();
                }
                else if (Peek() == "uniform" || Peek() == "setting")
                {
                    Declaration();
                }
                else if (Accept("const"))
                {
                    Constant();
                }
                else if (Peek(2) == "(")
                {
                    const std::string returnType = Take();
                    const std::string name = Take();
                    std::vector<std::string> ports = { returnType };
                    Expect("(");
                    locals.clear();
                    while (!Done() && Peek() != ")")
                    {
                        const std::string type = Take();
                        locals.insert(Peek());
                        ports.push_back(type + " " + Take());
                        Accept(",");
                    }
                    Expect(")");
                    const int id = Add(Kind::FunctionEntry, name, std::move(ports));
                    for (const auto& parameter : GetParameters(graph.nodes.back()))
                    {
                        parameters[parameter.name] = id;
                    }
                    Block(id, "then");
                    parameters.clear();
                    locals.clear();
                    if (name == "main")
                    {
                        mainEntry = id;
                        mainLast = static_cast<int>(graph.nodes.size());
                    }
                }
                else
                {
                    error = std::format("Unexpected '{}' outside a function", Peek());
                }
            }
        }
    };

    static bool IsDeclaration(const ShaderGraphNode& node)
    {
        return node.kind == Kind::Assign && !node.types.empty() && node.types.front().starts_with("declare ");
    }

    static std::string DeclaredType(const ShaderGraphNode& node)
    {
        return IsDeclaration(node) ? node.types.front().substr(std::string_view("declare ").size()) : std::string{};
    }

    struct MainBuilder
    {
        Importer& importer;
        ShaderGraph& graph;
        int entry = 0;
        int output = 0;
        std::vector<int> statements = {};
        std::vector<int> locals = {};
        std::set<int> removed = {};

        ShaderGraphNode& Node(const int id) const { return graph.nodes[id - 1]; }

        bool InMain(const int id) const { return id > entry && id <= importer.mainLast; }

        int Source(const int node, const std::string& pin) const
        {
            const auto it = std::ranges::find_if(graph.links, [&](const auto& link) { return link.toNode == node && link.toPin == pin; });
            return it == graph.links.end() ? 0 : it->fromNode;
        }

        std::string RootName(int id) const
        {
            while (id != 0)
            {
                const auto& node = Node(id);
                if (node.kind == Kind::Variable)
                {
                    return node.name;
                }
                id = Source(id, node.kind == Kind::Index ? "array" : "value");
            }
            return {};
        }

        std::vector<int> Variables(const std::string& name, const bool inMain) const
        {
            std::vector<int> ret = {};
            for (const auto& node : graph.nodes)
            {
                if (node.kind == Kind::Variable && node.name == name && !removed.contains(node.id) && InMain(node.id) == inMain)
                {
                    ret.push_back(node.id);
                }
            }
            return ret;
        }

        std::vector<int> Writes(const std::string& name) const
        {
            std::vector<int> ret = {};
            for (const auto& node : graph.nodes)
            {
                if (node.kind == Kind::Assign && InMain(node.id) && RootName(Source(node.id, "target")) == name)
                {
                    ret.push_back(node.id);
                }
            }
            return ret;
        }

        void References(const int id, std::set<std::string>& names) const
        {
            if (id == 0)
            {
                return;
            }
            if (Node(id).kind == Kind::Variable)
            {
                names.insert(Node(id).name);
            }
            for (const auto& link : graph.links)
            {
                if (link.toNode == id && link.toPin != "in")
                {
                    References(link.fromNode, names);
                }
            }
        }

        std::string AddLocal(const ImportPort& port)
        {
            std::string name = port.name;
            if (name.starts_with("in_") || name.starts_with("out_"))
            {
                name = "local_" + port.port;
                for (const int id : Variables(port.name, true))
                {
                    Node(id).name = name;
                }
            }
            locals.push_back(importer.AddDeclaration(port.type, name));
            return name;
        }

        void Input(const ImportPort& port)
        {
            for (const int id : Variables(port.name, false))
            {
                Node(id).name = "in_" + port.port;
            }
            if (!Writes(port.name).empty())
            {
                AddLocal(port);
                importer.Link(entry, port.port, locals.back(), "value");
                return;
            }
            for (const int id : Variables(port.name, true))
            {
                for (auto& link : graph.links)
                {
                    if (link.fromNode == id)
                    {
                        link.fromNode = entry;
                        link.fromPin = port.port;
                    }
                }
                removed.insert(id);
            }
        }

        bool CanWireDirectly(const ImportPort& port, const std::vector<int>& writes) const
        {
            if (writes.size() != 1 || !std::ranges::contains(statements, writes.front()) || Node(writes.front()).name != "=")
            {
                return false;
            }
            const int assign = writes.front();
            const int target = Source(assign, "target");
            if (Node(target).kind != Kind::Variable || Variables(port.name, true) != std::vector<int>{ target })
            {
                return false;
            }
            if (std::ranges::any_of(graph.nodes, [this](const auto& node) { return node.kind == Kind::Return && InMain(node.id); }))
            {
                return false;
            }

            std::set<std::string> references = {};
            References(Source(assign, "value"), references);
            return std::ranges::none_of(references, [this, assign](const std::string& name)
            {
                return std::ranges::any_of(Writes(name), [assign](const int write) { return write > assign; });
            });
        }

        bool SubtreeReferences(const int statement, const std::string& name) const
        {
            std::set<std::string> references = {};
            References(statement, references);
            if (references.contains(name))
            {
                return true;
            }
            return std::ranges::any_of(graph.links, [this, statement, &name](const auto& link)
            {
                return link.fromNode == statement && link.toPin == "in" && link.fromPin != "then" && ChainReferences(link.toNode, name);
            });
        }

        bool ChainReferences(const int first, const std::string& name) const
        {
            if (SubtreeReferences(first, name))
            {
                return true;
            }
            return std::ranges::any_of(graph.links, [this, first, &name](const auto& link)
            {
                return link.fromNode == first && link.toPin == "in" && link.fromPin == "then" && ChainReferences(link.toNode, name);
            });
        }

        bool OverwrittenBeforeUse(const std::string& name) const
        {
            if (std::ranges::any_of(graph.nodes, [this](const auto& node) { return node.kind == Kind::Return && InMain(node.id); }))
            {
                return false;
            }
            const auto first = std::ranges::find_if(statements, [this, &name](const int id) { return SubtreeReferences(id, name); });
            if (first == statements.end() || Node(*first).kind != Kind::Assign || Node(*first).name != "=" ||
                IsDeclaration(Node(*first)))
            {
                return false;
            }
            const int target = Source(*first, "target");
            std::set<std::string> read = {};
            References(Source(*first, "value"), read);
            return Node(target).kind == Kind::Variable && Node(target).name == name && !read.contains(name);
        }

        void Output(const ImportPort& port)
        {
            const auto writes = Writes(port.name);
            const bool usedInMain = !Variables(port.name, true).empty();
            const auto usedElsewhere = Variables(port.name, false);
            if (!usedElsewhere.empty())
            {
                if (usedInMain)
                {
                    importer.error = std::format("'{}' is an output used both by main and by another function", port.name);
                }
                for (const int id : usedElsewhere)
                {
                    Node(id).name = "out_" + port.port;
                }
                return;
            }
            if (!usedInMain)
            {
                return;
            }

            if (CanWireDirectly(port, writes))
            {
                const int assign = writes.front();
                const int target = Source(assign, "target");
                for (auto& link : graph.links)
                {
                    if (link.toNode == assign && link.toPin == "value")
                    {
                        link.toNode = output;
                        link.toPin = port.port;
                    }
                }
                removed.insert(assign);
                removed.insert(target);
                std::erase(statements, assign);
                return;
            }

            const bool keepsValue = !OverwrittenBeforeUse(port.name);
            const auto name = AddLocal(port);
            if (keepsValue)
            {
                importer.Link(importer.Add(Kind::Variable, "out_" + port.port), "value", locals.back(), "value");
            }
            importer.Link(importer.Add(Kind::Variable, name), "value", output, port.port);
        }

        void Build()
        {
            entry = importer.mainEntry;
            for (int id = entry;;)
            {
                const auto it = std::ranges::find_if(graph.links, [id, this](const auto& link)
                {
                    return link.fromNode == id && link.toPin == "in" && link.fromPin == "then";
                });
                if (it == graph.links.end())
                {
                    break;
                }
                id = it->toNode;
                statements.push_back(id);
            }

            output = importer.Add(Kind::Output, "");
            Node(entry).kind = Kind::Entry;
            Node(entry).name = "";
            Node(entry).ports.clear();

            for (const bool input : { true, false })
            {
                for (const auto& port : importer.ports)
                {
                    if (port.input != input)
                    {
                        continue;
                    }
                    input ? Input(port) : Output(port);
                }
            }

            auto chain = locals;
            chain.insert(chain.end(), statements.begin(), statements.end());
            std::erase_if(graph.links, [this](const auto& link)
            {
                const bool topLevel = link.toPin == "in" && link.fromPin == "then" &&
                    (link.fromNode == entry || std::ranges::contains(statements, link.fromNode) || removed.contains(link.fromNode));
                return topLevel || removed.contains(link.toNode) || removed.contains(link.fromNode);
            });

            const bool dataflow = std::ranges::all_of(chain, [this](const int id)
            {
                return IsDeclaration(Node(id)) && Source(id, "value") != 0;
            });
            if (dataflow)
            {
                for (const int id : chain)
                {
                    Inline(id);
                }
            }
            else
            {
                chain.push_back(output);
                int previous = entry;
                for (const int id : chain)
                {
                    importer.Link(previous, "then", id, "in");
                    previous = id;
                }
            }

            Prune();
            PruneConstants();
            AddPorts();
            Compact();
        }

        void Inline(const int declaration)
        {
            const auto value = std::ranges::find_if(graph.links, [declaration](const auto& link)
            {
                return link.toNode == declaration && link.toPin == "value";
            });
            const int source = value->fromNode;
            const std::string pin = value->fromPin;
            if (DeclaredType(Node(declaration)) == "float" && Node(source).kind == Kind::Constant && Node(source).name == "int")
            {
                Node(source).name = "float";
            }

            for (const int variable : Variables(Node(declaration).ports.front(), true))
            {
                for (auto& link : graph.links)
                {
                    if (link.fromNode == variable)
                    {
                        link.fromNode = source;
                        link.fromPin = pin;
                    }
                }
                removed.insert(variable);
            }
            removed.insert(declaration);
            std::erase_if(graph.links, [declaration](const auto& link) { return link.toNode == declaration; });
        }

        void Prune()
        {
            const auto isExpression = [](const Kind kind)
            {
                return kind != Kind::Entry && kind != Kind::Output && kind != Kind::FunctionEntry &&
                    kind != Kind::Assign && kind != Kind::If && kind != Kind::For && kind != Kind::Return &&
                    kind != Kind::Scope && kind != Kind::Evaluate;
            };
            const auto isUnused = [this](const ShaderGraphNode& node)
            {
                return std::ranges::none_of(graph.links, [&node](const auto& link) { return link.fromNode == node.id; });
            };

            bool changed = true;
            while (changed)
            {
                changed = false;
                for (const auto& node : graph.nodes)
                {
                    if (removed.contains(node.id) || !isExpression(node.kind) || !isUnused(node))
                    {
                        continue;
                    }
                    removed.insert(node.id);
                    std::erase_if(graph.links, [&node](const auto& link) { return link.toNode == node.id; });
                    changed = true;
                }
            }
        }

        void PruneConstants()
        {
            std::set<std::string> used = {};
            for (const auto& node : graph.nodes)
            {
                if (removed.contains(node.id))
                {
                    continue;
                }
                if (node.kind == Kind::Variable)
                {
                    used.insert(node.name);
                }
                used.insert(GetNodePort(node, 2));
            }

            std::vector<ShaderGraphConstant> kept = {};
            for (auto& constant : graph.constants | std::views::reverse)
            {
                if (!used.contains(constant.name))
                {
                    continue;
                }
                std::string word = {};
                for (const char c : constant.value + " ")
                {
                    if (std::isalnum(static_cast<unsigned char>(c)) || c == '_')
                    {
                        word += c;
                        continue;
                    }
                    used.insert(word);
                    word.clear();
                }
                kept.insert(kept.begin(), constant);
            }
            graph.constants = std::move(kept);
        }

        void AddPorts()
        {
            for (const auto& port : importer.ports)
            {
                auto& node = Node(port.input ? entry : output);
                const auto name = (port.input ? "in_" : "out_") + port.port;
                const bool linked = std::ranges::any_of(graph.links, [&](const auto& link)
                {
                    return port.input ? link.fromNode == node.id && link.fromPin == port.port
                                      : link.toNode == node.id && link.toPin == port.port;
                });
                const bool referenced = std::ranges::any_of(graph.nodes, [&](const auto& other)
                {
                    return other.kind == Kind::Variable && other.name == name && !removed.contains(other.id);
                });
                if (linked || referenced)
                {
                    node.ports.push_back(port.port);
                    node.types.push_back(port.port + " " + port.type);
                }
            }

            std::map<std::string, ImportUniform> sizes = {};
            for (const auto& node : graph.nodes)
            {
                const auto size = GetNodePort(node, 2);
                const bool sized = node.kind == Kind::Uniform || node.kind == Kind::TextureSample || node.kind == Kind::TextureCompare;
                if (sized && !removed.contains(node.id) && importer.settings.contains(size))
                {
                    sizes[size] = importer.settings.at(size);
                }
            }
            for (const auto& [name, setting] : sizes)
            {
                const bool present = std::ranges::any_of(graph.nodes, [this, &name](const auto& node)
                {
                    return node.kind == Kind::Setting && node.name == name && !removed.contains(node.id);
                });
                if (!present && !(setting.type == "int" && setting.flags == "internal"))
                {
                    importer.Add(Kind::Setting, name, { setting.type, setting.flags });
                }
            }
        }

        void Compact()
        {
            std::map<int, int> ids = {};
            std::vector<ShaderGraphNode> nodes = {};
            for (auto& node : graph.nodes)
            {
                if (!removed.contains(node.id))
                {
                    ids[node.id] = static_cast<int>(nodes.size()) + 1;
                    node.id = ids[node.id];
                    nodes.push_back(std::move(node));
                }
            }
            graph.nodes = std::move(nodes);
            for (auto& link : graph.links)
            {
                link.fromNode = ids[link.fromNode];
                link.toNode = ids[link.toNode];
            }
        }
    };

    struct VectorCleanup
    {
        ShaderGraph& graph;
        const std::vector<ImportPort>& ports;
        std::map<std::tuple<int, std::string, int>, int> splits = {};
        std::set<int> orphans = {};
        std::set<int> targets = {};

        ShaderGraphNode& Node(const int id) const { return graph.nodes[id - 1]; }

        int Add(const Kind kind, const std::string& name, const std::string& function)
        {
            ShaderGraphNode node = {};
            node.id = static_cast<int>(graph.nodes.size()) + 1;
            node.kind = kind;
            node.name = name;
            node.function = function;
            graph.nodes.push_back(node);
            return node.id;
        }

        ImportExpression Source(const int node, const std::string& pin) const
        {
            const auto it = std::ranges::find_if(graph.links, [&](const auto& link) { return link.toNode == node && link.toPin == pin; });
            return it == graph.links.end() ? ImportExpression{} : ImportExpression{ it->fromNode, it->fromPin };
        }

        void Link(const ImportExpression& from, const int node, const std::string& pin)
        {
            ShaderGraphLink link = {};
            link.fromNode = from.node;
            link.fromPin = from.pin;
            link.toNode = node;
            link.toPin = pin;
            graph.links.push_back(link);
        }

        void Disconnect(const int node, const std::string& pin)
        {
            std::erase_if(graph.links, [&](const auto& link)
            {
                if (link.toNode != node || link.toPin != pin)
                {
                    return false;
                }
                orphans.insert(link.fromNode);
                return true;
            });
        }

        void Redirect(const int node, const ImportExpression& to)
        {
            for (auto& link : graph.links)
            {
                if (link.fromNode == node && link.toPin != "in")
                {
                    link.fromNode = to.node;
                    link.fromPin = to.pin;
                }
            }
            orphans.insert(node);
        }

        static int Components(const std::string& type)
        {
            if (type == "float" || type == "int" || type == "bool") return 1;
            if (type == "vec2" || type == "ivec2") return 2;
            if (type == "vec3" || type == "ivec3") return 3;
            if (type == "vec4" || type == "ivec4") return 4;
            return 0;
        }

        static std::string Swizzle(const std::string& name)
        {
            std::string ret = {};
            for (const char c : name)
            {
                const auto xyzw = std::string_view("xyzw").find(c);
                const auto rgba = std::string_view("rgba").find(c);
                if (xyzw == std::string_view::npos && rgba == std::string_view::npos)
                {
                    return {};
                }
                ret += "xyzw"[xyzw != std::string_view::npos ? xyzw : rgba];
            }
            return ret.size() > 4 ? std::string{} : ret;
        }

        std::string PortType(const std::string& variable) const
        {
            const auto it = std::ranges::find_if(ports, [&variable](const ImportPort& port)
            {
                return port.name == variable || (port.input ? "in_" : "out_") + port.port == variable;
            });
            return it == ports.end() ? std::string{} : it->type;
        }

        std::string TypeOf(const ImportExpression& value) const
        {
            if (value.node == 0)
            {
                return {};
            }
            const auto& node = Node(value.node);
            switch (node.kind)
            {
                case Kind::Entry: return GetPortType(graph, node, value.pin);
                case Kind::FunctionEntry:
                    for (const auto& parameter : GetParameters(node))
                    {
                        if (parameter.name == value.pin)
                        {
                            return parameter.type;
                        }
                    }
                    return {};
                case Kind::Constant:
                case Kind::Combine: return node.name;
                case Kind::Uniform:
                case Kind::Setting: return GetNodePort(node, 0);
                case Kind::TextureSample: return value.pin == "rgba" ? "vec4" : value.pin == "rgb" ? "vec3" : "float";
                case Kind::TextureCompare: return "float";
                case Kind::For: return GetNodePort(node, 0);
                case Kind::Split: return TypeOf(Source(node.id, "value")).starts_with("ivec") ? "int" : "float";
                case Kind::Member:
                    return node.name.size() == 1 ? "float" : "vec" + std::to_string(node.name.size());
                case Kind::Variable:
                {
                    const auto constant = std::ranges::find(graph.constants, node.name, &ShaderGraphConstant::name);
                    if (constant != graph.constants.end())
                    {
                        return constant->type;
                    }
                    for (const auto& other : graph.nodes)
                    {
                        if (other.function != node.function)
                        {
                            continue;
                        }
                        if (IsDeclaration(other) && other.ports.front() == node.name)
                        {
                            return DeclaredType(other);
                        }
                    }
                    return PortType(node.name);
                }
                case Kind::Operator:
                {
                    if (node.name != "+" && node.name != "-" && node.name != "*" && node.name != "/")
                    {
                        return "bool";
                    }
                    const auto a = TypeOf(Source(node.id, "a"));
                    const auto b = TypeOf(Source(node.id, "b"));
                    if (Source(node.id, "a").node == 0) return b;
                    if (a.starts_with("mat") && Components(b) > 1) return b;
                    if (b.starts_with("mat") && Components(a) > 1) return a;
                    if (a.empty() || b.empty()) return {};
                    if (Components(a) == 1 && a != "float") return b;
                    if (a == "float" && b != "int") return b;
                    return a;
                }
                case Kind::Function:
                {
                    if (node.name == "length" || node.name == "dot")
                    {
                        return "float";
                    }
                    for (const auto& pin : GetInputPins(node))
                    {
                        const auto type = TypeOf(Source(node.id, pin));
                        if (type.empty() || Components(type) > 1)
                        {
                            return type;
                        }
                    }
                    return "float";
                }
                case Kind::Call:
                    if (Components(node.name) > 0 || node.name.starts_with("mat"))
                    {
                        return node.name;
                    }
                    for (const auto& other : graph.nodes)
                    {
                        if (other.kind == Kind::FunctionEntry && other.name == node.name)
                        {
                            return GetNodePort(other, 0);
                        }
                    }
                    return node.name == "transpose" || node.name == "inverse" ? TypeOf(Source(node.id, "a0")) : std::string{};
                case Kind::Index:
                {
                    const auto array = TypeOf(Source(node.id, "array"));
                    if (const auto bracket = array.find('['); bracket != std::string::npos)
                    {
                        return array.substr(0, bracket);
                    }
                    if (array.starts_with("mat")) return "vec" + array.substr(3);
                    return Components(array) > 1 ? "float" : std::string{};
                }
                default: return {};
            }
        }

        ImportExpression Split(const ImportExpression& value, const char component, const int consumer)
        {
            auto& split = splits[{ value.node, value.pin, consumer }];
            if (split == 0)
            {
                split = Add(Kind::Split, "", Node(value.node).function);
                Link(value, split, "value");
            }
            return { split, std::string(1, component) };
        }

        ImportExpression Component(const ImportExpression& value, const char component, const int consumer)
        {
            const auto index = std::string_view("xyzw").find(component);
            const auto& node = Node(value.node);
            if (node.kind == Kind::TextureSample && (value.pin == "rgba" || value.pin == "rgb"))
            {
                return { value.node, std::string(1, "rgba"[index]) };
            }
            if (node.kind == Kind::Combine)
            {
                if (const auto source = Source(value.node, std::string(1, component)); source.node != 0)
                {
                    if (Components(TypeOf(source)) == 1)
                    {
                        orphans.insert(value.node);
                        return source;
                    }
                }
            }
            return Split(value, component, consumer);
        }

        void Members()
        {
            for (int id = 1, count = static_cast<int>(graph.nodes.size()); id <= count; ++id)
            {
                const auto swizzle = Node(id).kind == Kind::Member ? Swizzle(Node(id).name) : std::string{};
                const auto source = Source(id, "value");
                if (swizzle.empty() || source.node == 0 || (targets.contains(id) && swizzle.size() > 1))
                {
                    continue;
                }
                const bool sample = Node(source.node).kind == Kind::TextureSample && source.pin == "rgba";
                if (sample && swizzle == "xyz")
                {
                    Redirect(id, { source.node, "rgb" });
                }
                else if (sample && swizzle == "xyzw")
                {
                    Redirect(id, source);
                }
                else if (swizzle.size() == 1)
                {
                    const auto use = std::ranges::find_if(graph.links, [id](const auto& link) { return link.fromNode == id && link.toPin != "in"; });
                    Redirect(id, Component(source, swizzle.front(), use == graph.links.end() ? 0 : use->toNode));
                }
                else
                {
                    const int combine = Add(Kind::Combine, "vec" + std::to_string(swizzle.size()), Node(id).function);
                    std::vector<ImportExpression> parts = {};
                    for (const char c : swizzle)
                    {
                        parts.push_back(Component(source, c, combine));
                    }
                    for (size_t i = 0; i < parts.size(); ++i)
                    {
                        Link(parts[i], combine, std::string(1, "xyzw"[i]));
                    }
                    Redirect(id, { combine, "result" });
                }
            }
        }

        std::optional<float> Literal(const ImportExpression& value) const
        {
            if (value.node == 0)
            {
                return std::nullopt;
            }
            const auto& node = Node(value.node);
            if (node.kind == Kind::Constant && Components(node.name) == 1)
            {
                return node.value.x;
            }
            if (node.kind == Kind::Operator && node.name == "-" && Source(node.id, "a").node == 0)
            {
                if (const auto operand = Literal(Source(node.id, "b")))
                {
                    return -*operand;
                }
            }
            return std::nullopt;
        }

        void Constructors()
        {
            for (int id = 1, count = static_cast<int>(graph.nodes.size()); id <= count; ++id)
            {
                const std::string type = Node(id).name;
                if (Node(id).kind != Kind::Call || (type != "vec2" && type != "vec3" && type != "vec4"))
                {
                    continue;
                }
                const auto size = static_cast<size_t>(Components(type));
                const auto pins = Node(id).ports;
                std::vector<ImportExpression> arguments = {};
                for (const auto& pin : pins)
                {
                    arguments.push_back(Source(id, pin));
                }
                if (arguments.empty() || std::ranges::any_of(arguments, [](const auto& a) { return a.node == 0; }))
                {
                    continue;
                }

                const bool literal = (arguments.size() == size || arguments.size() == 1) &&
                    std::ranges::all_of(arguments, [this](const auto& a) { return Literal(a).has_value(); });
                if (literal)
                {
                    float values[4] = {};
                    for (size_t i = 0; i < size; ++i)
                    {
                        values[i] = *Literal(arguments[arguments.size() == 1 ? 0 : i]);
                    }
                    for (const auto& pin : pins)
                    {
                        Disconnect(id, pin);
                    }
                    Node(id).kind = Kind::Constant;
                    Node(id).value = { values[0], values[1], values[2], values[3] };
                    Node(id).ports.clear();
                    for (auto& link : graph.links)
                    {
                        if (link.fromNode == id)
                        {
                            link.fromPin = "value";
                        }
                    }
                    continue;
                }

                std::vector<int> counts = {};
                for (const auto& argument : arguments)
                {
                    const int components = Components(TypeOf(argument));
                    counts.push_back(components != 0 ? components : arguments.size() == size ? 1 : 0);
                }
                if (std::ranges::contains(counts, 0))
                {
                    continue;
                }
                if (arguments.size() == 1 && static_cast<size_t>(counts.front()) == size)
                {
                    Redirect(id, arguments.front());
                    continue;
                }

                std::vector<ImportExpression> parts = {};
                if (arguments.size() == 1 && counts.front() == 1)
                {
                    parts.assign(size, arguments.front());
                }
                else
                {
                    for (size_t i = 0; i < arguments.size(); ++i)
                    {
                        for (int c = 0; c < counts[i] && parts.size() < size; ++c)
                        {
                            parts.push_back(counts[i] == 1 ? arguments[i] : Component(arguments[i], "xyzw"[c], id));
                        }
                    }
                }
                if (parts.size() != size)
                {
                    continue;
                }
                for (const auto& pin : pins)
                {
                    Disconnect(id, pin);
                }
                Node(id).kind = Kind::Combine;
                Node(id).ports.clear();
                for (size_t i = 0; i < size; ++i)
                {
                    Link(parts[i], id, std::string(1, "xyzw"[i]));
                }
            }
        }

        bool Reads(const ImportExpression& value, const std::string& name) const
        {
            if (value.node == 0)
            {
                return false;
            }
            if (Node(value.node).kind == Kind::Variable && Node(value.node).name == name)
            {
                return true;
            }
            return std::ranges::any_of(graph.links, [&](const auto& link)
            {
                return link.toNode == value.node && link.toPin != "in" && Reads({ link.fromNode, link.fromPin }, name);
            });
        }

        ImportExpression Clone(const ImportExpression& value)
        {
            if (Node(value.node).kind == Kind::For)
            {
                return value;
            }
            ShaderGraphNode node = Node(value.node);
            node.id = static_cast<int>(graph.nodes.size()) + 1;
            graph.nodes.push_back(node);
            std::vector<ShaderGraphLink> inputs = {};
            std::ranges::copy_if(graph.links, std::back_inserter(inputs), [&value](const auto& link)
            {
                return link.toNode == value.node && link.toPin != "in";
            });
            for (const auto& input : inputs)
            {
                Link(Clone({ input.fromNode, input.fromPin }), node.id, input.toPin);
            }
            return { node.id, value.pin };
        }

        void SwizzleAssignments()
        {
            for (int id = 1, count = static_cast<int>(graph.nodes.size()); id <= count; ++id)
            {
                if (Node(id).kind != Kind::Assign)
                {
                    continue;
                }
                const int member = Source(id, "target").node;
                const auto swizzle = member != 0 && Node(member).kind == Kind::Member ? Swizzle(Node(member).name) : std::string{};
                const auto base = member != 0 ? Source(member, "value") : ImportExpression{};
                auto value = Source(id, "value");
                const int components = Components(TypeOf(value));
                if (swizzle.size() < 2 || base.node == 0 || Node(base.node).kind != Kind::Variable ||
                    (components != 1 && components != static_cast<int>(swizzle.size())))
                {
                    continue;
                }

                const auto function = Node(id).function;
                const auto op = Node(id).name;
                const auto type = TypeOf(value);
                if (Reads(value, Node(base.node).name))
                {
                    const auto name = std::format("swizzle_{}", id);
                    const int declare = Add(Kind::Assign, "=", function);
                    Node(declare).ports = { name };
                    Node(declare).types = { "declare " + type };
                    for (auto& link : graph.links)
                    {
                        if (link.toNode == id && link.toPin == "in")
                        {
                            link.toNode = declare;
                        }
                    }
                    Disconnect(id, "value");
                    Link(value, declare, "value");
                    Link({ declare, "then" }, id, "in");
                    value = { Add(Kind::Variable, name, function), "value" };
                }
                else
                {
                    Disconnect(id, "value");
                }
                Disconnect(id, "target");

                std::vector<int> chain = { id };
                for (size_t i = 1; i < swizzle.size(); ++i)
                {
                    chain.push_back(Add(Kind::Assign, op, function));
                }
                for (auto& link : graph.links)
                {
                    if (link.fromNode == id && link.fromPin == "then" && link.toPin == "in")
                    {
                        link.fromNode = chain.back();
                    }
                }
                std::vector<ImportExpression> parts = {};
                for (size_t i = 0; i < swizzle.size(); ++i)
                {
                    parts.push_back(components == 1 ? value : Component(value, "xyzw"[i], id));
                }
                for (size_t i = 0; i < swizzle.size(); ++i)
                {
                    Link(Split(i == 0 ? base : Clone(base), swizzle[i], chain[i]), chain[i], "target");
                    Link(i == 0 ? parts[i] : Clone(parts[i]), chain[i], "value");
                    orphans.insert(parts[i].node);
                    if (i > 0)
                    {
                        Link({ chain[i - 1], "then" }, chain[i], "in");
                    }
                }
            }
        }

        void ShareInputs()
        {
            std::set<int> written = {};
            for (const auto& node : graph.nodes)
            {
                if (node.kind != Kind::Assign)
                {
                    continue;
                }
                for (int id = Source(node.id, "target").node; id != 0;)
                {
                    written.insert(id);
                    id = Source(id, Node(id).kind == Kind::Index ? "array" : "value").node;
                }
            }

            const auto isStatement = [](const Kind kind)
            {
                return kind == Kind::Assign || kind == Kind::If || kind == Kind::For || kind == Kind::Return || kind == Kind::Evaluate ||
                    kind == Kind::Scope || kind == Kind::Output;
            };
            for (int root = 1, count = static_cast<int>(graph.nodes.size()); root <= count; ++root)
            {
                if (!isStatement(Node(root).kind))
                {
                    continue;
                }

                std::set<int> visited = { root };
                std::vector<int> ordered = {};
                std::function<void(int)> visit = [&](const int id)
                {
                    for (const auto& link : graph.links)
                    {
                        if (link.toNode == id && link.toPin != "in" && link.toPin != "target" &&
                            !isStatement(Node(link.fromNode).kind) && visited.insert(link.fromNode).second)
                        {
                            visit(link.fromNode);
                        }
                    }
                    ordered.push_back(id);
                };
                visit(root);

                std::map<std::string, int> shared = {};
                for (const int id : ordered)
                {
                    const auto& node = Node(id);
                    const auto kind = node.kind;
                    const bool input = kind == Kind::Variable || kind == Kind::Uniform || kind == Kind::Setting ||
                        kind == Kind::Split || kind == Kind::Member || kind == Kind::Index;
                    if (!input || written.contains(id))
                    {
                        continue;
                    }

                    std::set<std::string> inputs = {};
                    for (const auto& link : graph.links)
                    {
                        if (link.toNode == id)
                        {
                            inputs.insert(std::format("{} {} {}", link.toPin, link.fromNode, link.fromPin));
                        }
                    }
                    auto key = std::format("{} {} {}", static_cast<int>(kind), node.name, node.function);
                    for (const auto& part : node.ports)
                    {
                        key += " " + part;
                    }
                    for (const auto& part : inputs)
                    {
                        key += " " + part;
                    }

                    const auto [existing, added] = shared.try_emplace(key, id);
                    if (added)
                    {
                        continue;
                    }
                    for (auto& link : graph.links)
                    {
                        if (link.fromNode == id && visited.contains(link.toNode))
                        {
                            link.fromNode = existing->second;
                        }
                    }
                    orphans.insert(id);
                }
            }
        }

        void RemoveOrphans()
        {
            std::set<int> removed = {};
            std::vector<int> pending(orphans.begin(), orphans.end());
            while (!pending.empty())
            {
                const int id = pending.back();
                pending.pop_back();
                const auto kind = Node(id).kind;
                const bool expression = kind == Kind::Constant || kind == Kind::Member || kind == Kind::Split || kind == Kind::Combine ||
                    kind == Kind::Operator || kind == Kind::Variable || kind == Kind::Call || kind == Kind::Uniform ||
                    kind == Kind::Setting || kind == Kind::Index;
                if (!expression || removed.contains(id) ||
                    std::ranges::any_of(graph.links, [id](const auto& link) { return link.fromNode == id; }))
                {
                    continue;
                }
                removed.insert(id);
                std::erase_if(graph.links, [id, &pending](const auto& link)
                {
                    if (link.toNode != id)
                    {
                        return false;
                    }
                    pending.push_back(link.fromNode);
                    return true;
                });
            }

            std::map<int, int> ids = {};
            std::vector<ShaderGraphNode> nodes = {};
            for (auto& node : graph.nodes)
            {
                if (!removed.contains(node.id))
                {
                    ids[node.id] = static_cast<int>(nodes.size()) + 1;
                    node.id = ids[node.id];
                    nodes.push_back(std::move(node));
                }
            }
            graph.nodes = std::move(nodes);
            for (auto& link : graph.links)
            {
                link.fromNode = ids[link.fromNode];
                link.toNode = ids[link.toNode];
            }
        }

        void Run()
        {
            for (const auto& node : graph.nodes)
            {
                if (node.kind != Kind::Assign)
                {
                    continue;
                }
                for (int id = Source(node.id, "target").node; id != 0;)
                {
                    targets.insert(id);
                    id = Source(id, Node(id).kind == Kind::Index ? "array" : "value").node;
                }
            }
            Members();
            Constructors();
            SwizzleAssignments();
            ShareInputs();
            RemoveOrphans();
        }
    };

    struct LayoutContext
    {
        ShaderGraph& graph;
        std::map<std::pair<int, std::string>, int> inputs = {};
        std::map<std::pair<int, std::string>, int> next = {};
        std::set<int> placed = {};
        bool statements = false;
    };

    static ShaderGraphNode& NodeAt(LayoutContext& context, const int id)
    {
        return context.graph.nodes[id - 1];
    }

    static math::Vec2 EstimateSize(const ShaderGraph& graph, const ShaderGraphNode& node, const bool statements)
    {
        const auto size = GetShaderNodeSize(graph, node, statements);
        return { size.x, size.y };
    }

    static void AssignLevels(LayoutContext& context, const int id, const size_t level, std::map<int, size_t>& levels)
    {
        const auto [it, added] = levels.try_emplace(id, level);
        if (!added && it->second >= level)
        {
            return;
        }
        it->second = level;
        for (const auto& pin : GetInputPins(NodeAt(context, id), context.statements))
        {
            if (const auto input = context.inputs.find({ id, pin }); pin != "in" && input != context.inputs.end())
            {
                AssignLevels(context, input->second, level + 1, levels);
            }
        }
    }

    static std::vector<float> ColumnWidths(LayoutContext& context, const std::map<int, size_t>& levels)
    {
        std::vector<float> widths = {};
        for (const auto& [id, level] : levels)
        {
            widths.resize(std::max(widths.size(), level + 1), 0.f);
            widths[level] = std::max(widths[level], EstimateSize(context.graph, NodeAt(context, id), context.statements).x);
        }
        return widths;
    }

    static float PlaceExpression(LayoutContext& context, const int id, const std::map<int, size_t>& levels,
                                 const std::vector<float>& columns, const float y, std::set<int>& placed)
    {
        if (!placed.insert(id).second)
        {
            return y;
        }
        auto& node = NodeAt(context, id);
        node.position = { columns[levels.at(id)], y };
        float bottom = y;
        for (const auto& pin : GetInputPins(node, context.statements))
        {
            if (const auto it = context.inputs.find({ id, pin }); pin != "in" && it != context.inputs.end())
            {
                bottom = PlaceExpression(context, it->second, levels, columns, bottom, placed);
            }
        }
        return std::max(bottom, y + EstimateSize(context.graph, node, context.statements).y + RowSpacing);
    }

    static math::Vec2 LayoutChain(LayoutContext& context, int id, std::string pin, const math::Vec2& origin)
    {
        float x = origin.x;
        float bottom = origin.y;
        while (true)
        {
            const auto link = context.next.find({ id, pin });
            if (link == context.next.end() || !context.placed.insert(link->second).second)
            {
                break;
            }
            id = link->second;
            pin = "then";

            const auto sections = GetSectionPins(NodeAt(context, id));
            for (const auto& section : sections)
            {
                const float start = ui::util::NodeGraphContainer::StartLeft + ui::util::NodeGraphContainer::StartWidth;
                LayoutChain(context, id, section, { start + ColumnSpacing, ui::util::NodeGraphContainer::ContentTop });
            }

            std::map<int, size_t> levels = {};
            AssignLevels(context, id, 0, levels);
            const auto widths = ColumnWidths(context, levels);
            std::vector<float> columns(widths.size(), 0.f);
            float offset = x;
            for (size_t level = widths.size(); level-- > 1;)
            {
                columns[level] = offset;
                offset += widths[level] + ColumnSpacing;
            }
            columns[0] = offset;

            auto& node = NodeAt(context, id);
            node.position = { columns[0], origin.y };
            const auto size = EstimateSize(context.graph, node, context.statements);
            const float rows = static_cast<float>(GetInputPins(node, context.statements).size());
            const float inputsTop = sections.empty() ? size.y : ui::util::NodeGraphContainer::HeaderHeight + rows * 22.f;
            float expressionBottom = origin.y + inputsTop + RowSpacing;
            std::set<int> placed = {};
            for (const auto& input : GetInputPins(node, context.statements))
            {
                if (const auto it = context.inputs.find({ id, input }); input != "in" && it != context.inputs.end())
                {
                    expressionBottom = PlaceExpression(context, it->second, levels, columns, expressionBottom, placed);
                }
            }

            x = columns[0] + widths[0] + ColumnSpacing;
            bottom = std::max({ bottom, expressionBottom, origin.y + size.y });
        }
        return { x, bottom };
    }

    static int Depth(LayoutContext& context, const int id, std::map<int, int>& depths)
    {
        if (const auto it = depths.find(id); it != depths.end())
        {
            return it->second;
        }
        int depth = 1;
        for (const auto& link : context.graph.links)
        {
            if (link.toNode == id && NodeAt(context, link.fromNode).kind != Kind::Entry)
            {
                depth = std::max(depth, Depth(context, link.fromNode, depths) + 1);
            }
        }
        depths[id] = depth;
        return depth;
    }

    static float LayoutDataflow(LayoutContext& context, const int entry)
    {
        const auto output = std::ranges::find(context.graph.nodes, Kind::Output, &ShaderGraphNode::kind);
        std::map<int, int> depths = {};
        std::set<int> reachable = {};
        std::vector<int> pending = { output->id };
        while (!pending.empty())
        {
            const int id = pending.back();
            pending.pop_back();
            if (!reachable.insert(id).second)
            {
                continue;
            }
            for (const auto& link : context.graph.links)
            {
                if (link.toNode == id)
                {
                    pending.push_back(link.fromNode);
                }
            }
        }
        reachable.erase(entry);

        std::map<int, std::vector<int>> columns = {};
        for (const int id : reachable)
        {
            columns[Depth(context, id, depths)].push_back(id);
        }
        columns[0] = { entry };

        float x = 20.f;
        float bottom = 20.f;
        for (const auto& ids : columns | std::views::values)
        {
            float y = 20.f;
            float width = 0.f;
            for (const int id : ids)
            {
                auto& node = NodeAt(context, id);
                const auto size = EstimateSize(context.graph, node, false);
                node.position = { x, y };
                context.placed.insert(id);
                y += size.y + RowSpacing;
                width = std::max(width, size.x);
            }
            x += width + ColumnSpacing;
            bottom = std::max(bottom, y);
        }
        return bottom;
    }

    static void AssignShaderGraphFunctions(ShaderGraph& graph)
    {
        for (auto& entry : graph.nodes)
        {
            if (entry.kind != ShaderGraphNodeKind::FunctionEntry || !entry.function.empty())
            {
                continue;
            }
            entry.function = entry.name;

            std::vector<int> pending = { entry.id };
            while (!pending.empty())
            {
                const int id = pending.back();
                pending.pop_back();
                for (const auto& link : graph.links)
                {
                    const bool statement = link.toPin == "in";
                    if (statement ? link.fromNode != id : link.toNode != id)
                    {
                        continue;
                    }
                    auto* node = FindShaderGraphNode(graph, statement ? link.toNode : link.fromNode);
                    if (node && node->function.empty() && node->kind != ShaderGraphNodeKind::Entry && node->kind != ShaderGraphNodeKind::Output)
                    {
                        node->function = entry.function;
                        pending.push_back(node->id);
                    }
                }
            }
        }
    }

    static void RenumberShaderGraph(ShaderGraph& graph)
    {
        std::map<int, int> ids = {};
        for (auto& node : graph.nodes)
        {
            const int id = static_cast<int>(ids.size()) + 1;
            ids[node.id] = id;
            node.id = id;
        }
        for (auto& node : graph.nodes)
        {
            node.parent = node.parent != 0 ? ids[node.parent] : 0;
        }
        for (auto& local : graph.locals)
        {
            local.parent = local.parent != 0 ? ids[local.parent] : 0;
        }
        std::erase_if(graph.links, [&ids](const auto& link) { return !ids.contains(link.fromNode) || !ids.contains(link.toNode); });
        for (auto& link : graph.links)
        {
            link.fromNode = ids[link.fromNode];
            link.toNode = ids[link.toNode];
        }
    }

    static void SelectAssignTargets(ShaderGraph& graph)
    {
        std::vector<std::pair<int, std::string>> targets = {};
        for (const auto& node : graph.nodes)
        {
            if (node.kind == Kind::Assign && CanSelectAssignTarget(graph, node))
            {
                targets.emplace_back(node.id, GetAssignedVariable(graph, node));
            }
        }
        for (const auto& [id, name] : targets)
        {
            SetAssignedVariable(graph, id, name);
        }
        RenumberShaderGraph(graph);
    }

    static void AssignShaderGraphScopes(ShaderGraph& graph)
    {
        for (auto& node : graph.nodes)
        {
            node.parent = 0;
            node.section.clear();
        }

        std::set<int> statements = {};
        std::map<std::pair<int, std::string>, int> next = {};
        for (const auto& link : graph.links)
        {
            if (link.toPin == "in")
            {
                next[{ link.fromNode, link.fromPin }] = link.toNode;
                statements.insert(link.toNode);
            }
        }
        for (const auto& container : graph.nodes)
        {
            for (const auto& section : GetSectionPins(container))
            {
                std::set<int> seen = {};
                std::pair<int, std::string> pin = { container.id, section };
                for (auto it = next.find(pin); it != next.end() && seen.insert(it->second).second; it = next.find(pin))
                {
                    if (auto* node = FindShaderGraphNode(graph, it->second))
                    {
                        node->parent = container.id;
                        node->section = section;
                    }
                    pin = { it->second, "then" };
                }
            }
        }

        using Scope = std::vector<std::pair<int, std::string>>;
        const auto path = [&graph](const ShaderGraphNode& node)
        {
            Scope ret = {};
            int parent = node.parent;
            std::string section = node.section;
            while (parent != 0 && ret.size() < graph.nodes.size())
            {
                ret.insert(ret.begin(), { parent, section });
                const auto* container = FindShaderGraphNode(graph, parent);
                section = container ? container->section : "";
                parent = container ? container->parent : 0;
            }
            return ret;
        };

        std::map<int, Scope> scopes = {};
        std::function<Scope(int)> resolve = [&](const int id) -> Scope
        {
            auto* node = FindShaderGraphNode(graph, id);
            if (!node || node->kind == Kind::Entry || node->kind == Kind::FunctionEntry || node->kind == Kind::Output)
            {
                return {};
            }
            if (statements.contains(id))
            {
                return path(*node);
            }
            if (const auto it = scopes.find(id); it != scopes.end())
            {
                return it->second;
            }
            scopes[id] = {};
            std::optional<Scope> common = {};
            for (const auto& link : graph.links)
            {
                if (link.fromNode != id)
                {
                    continue;
                }
                const auto scope = resolve(link.toNode);
                if (!common)
                {
                    common = scope;
                    continue;
                }
                size_t length = 0;
                while (length < common->size() && length < scope.size() && (*common)[length] == scope[length])
                {
                    ++length;
                }
                common->resize(length);
            }
            scopes[id] = common.value_or(Scope{});
            return scopes[id];
        };
        for (auto& node : graph.nodes)
        {
            const auto scope = resolve(node.id);
            if (!statements.contains(node.id) && !scope.empty())
            {
                node.parent = scope.back().first;
                node.section = scope.back().second;
            }
        }
    }

    static std::optional<std::string> LiteralValue(const ShaderGraphNode& node, const std::string& type)
    {
        const bool promoted = type == "float" && node.name == "int";
        if (node.kind != Kind::Constant || (node.name != type && !promoted))
        {
            return std::nullopt;
        }
        if (type == "bool")
        {
            return node.value.x != 0.f ? "true" : "false";
        }
        if (type == "int")
        {
            return std::to_string(static_cast<int>(node.value.x));
        }
        const auto number = [](const float value)
        {
            const auto text = std::format("{}", value);
            return text.find_first_of(".en") == std::string::npos ? text + ".0" : text;
        };
        if (type == "float")
        {
            return number(node.value.x);
        }
        const float values[] = { node.value.x, node.value.y, node.value.z, node.value.w };
        const int size = type == "vec2" ? 2 : type == "vec3" ? 3 : 4;
        std::string ret = type + "(" + number(values[0]);
        for (int i = 1; i < size; ++i)
        {
            ret += ", " + number(values[i]);
        }
        return ret + ")";
    }

    static void RemoveStatement(ShaderGraph& graph, const int id)
    {
        const auto next = std::ranges::find_if(graph.links, [id](const auto& link)
        {
            return link.fromNode == id && link.fromPin == "then" && link.toPin == "in";
        });
        const int target = next == graph.links.end() ? 0 : next->toNode;
        for (auto& link : graph.links)
        {
            if (target != 0 && link.toNode == id && link.toPin == "in")
            {
                link.toNode = target;
            }
        }
        std::erase_if(graph.links, [id](const auto& link) { return link.fromNode == id || link.toNode == id; });
    }

    static void DeclareLocalVariables(ShaderGraph& graph)
    {
        std::set<int> removed = {};
        for (auto& node : graph.nodes)
        {
            if (!IsDeclaration(node))
            {
                continue;
            }
            ShaderGraphLocal local = {};
            local.id = static_cast<int>(graph.locals.size()) + 1;
            local.type = DeclaredType(node);
            local.name = node.ports.front();
            local.value = GetDefaultLocalValue(local.type);
            local.function = node.function;
            local.parent = node.parent;
            local.section = node.parent != 0 ? node.section : std::string{};
            node.types.clear();

            const auto link = std::ranges::find_if(graph.links, [&node](const auto& other)
            {
                return other.toNode == node.id && other.toPin == "value";
            });
            std::optional<std::string> literal = {};
            int source = 0;
            if (link != graph.links.end())
            {
                source = link->fromNode;
                if (const auto* constant = FindShaderGraphNode(graph, source))
                {
                    literal = LiteralValue(*constant, local.type);
                }
            }
            local.value = literal.value_or(local.value);
            const bool assigns = link != graph.links.end() && !literal;
            graph.locals.push_back(std::move(local));
            if (assigns)
            {
                continue;
            }
            RemoveStatement(graph, node.id);
            removed.insert(node.id);
            if (source != 0 && std::ranges::none_of(graph.links, [source](const auto& other) { return other.fromNode == source; }))
            {
                removed.insert(source);
            }
        }

        std::erase_if(graph.nodes, [&removed](const auto& node) { return removed.contains(node.id); });
        if (!HasStatements(graph))
        {
            std::erase_if(graph.links, [&graph](const auto& link)
            {
                const auto* target = FindShaderGraphNode(graph, link.toNode);
                return link.toPin == "in" && target && target->kind == Kind::Output;
            });
        }
        RenumberShaderGraph(graph);
    }

    static void LayoutGraph(ShaderGraph& graph)
    {
        LayoutContext context = { .graph = graph, .statements = HasStatements(graph) };
        for (const auto& link : graph.links)
        {
            if (link.toPin == "in")
            {
                context.next[{ link.fromNode, link.fromPin }] = link.toNode;
            }
            else if (graph.nodes[link.fromNode - 1].kind != Kind::Entry && graph.nodes[link.fromNode - 1].kind != Kind::FunctionEntry &&
                     graph.nodes[link.fromNode - 1].kind != Kind::For)
            {
                context.inputs[{ link.toNode, link.toPin }] = link.fromNode;
            }
        }

        std::vector<int> functions = {};
        for (const auto& node : graph.nodes)
        {
            if (node.kind == Kind::FunctionEntry || node.kind == Kind::Entry)
            {
                functions.push_back(node.id);
            }
        }
        std::ranges::stable_partition(functions, [&graph](const int id) { return graph.nodes[id - 1].kind == Kind::Entry; });

        float y = 20.f;
        for (const int id : functions)
        {
            auto& node = NodeAt(context, id);
            const bool main = node.kind == Kind::Entry;
            const float mainBottom = y;
            if (!main)
            {
                y = 20.f;
            }
            if (node.kind == Kind::Entry && !context.statements)
            {
                y = LayoutDataflow(context, id) + RowSpacing * 4.f;
                continue;
            }
            node.position = { 20.f, y };
            const auto size = EstimateSize(context.graph, node, context.statements);
            const auto extent = LayoutChain(context, id, "then", { 20.f + size.x + ColumnSpacing, y });
            y = std::max(extent.y, y + size.y) + RowSpacing * 4.f;
            if (!main)
            {
                y = mainBottom;
            }
        }

        for (const auto& node : graph.nodes)
        {
            const bool loose = node.kind == Kind::Setting && std::ranges::none_of(graph.links,
                [&node](const auto& link) { return link.fromNode == node.id; });
            if (context.placed.contains(node.id) || !loose)
            {
                continue;
            }
            std::map<int, size_t> levels = {};
            AssignLevels(context, node.id, 0, levels);
            const auto widths = ColumnWidths(context, levels);
            std::vector<float> columns(widths.size(), 0.f);
            float offset = 20.f;
            for (size_t level = widths.size(); level-- > 0;)
            {
                columns[level] = offset;
                offset += widths[level] + ColumnSpacing;
            }
            std::set<int> placed = {};
            y = PlaceExpression(context, node.id, levels, columns, y, placed);
        }
    }

    std::optional<ShaderGraph> ImportShaderSource(const std::string& source, std::string& outError)
    {
        if (!ShaderCompiler::CompileShaderSource(source, outError))
        {
            return std::nullopt;
        }

        Importer importer = {};
        auto lexer = compiler::Lexer::FromSource(source + "\n");
        while (!lexer.Finished())
        {
            const auto next = lexer.PeekToken();
            if (!std::holds_alternative<compiler::Token>(next))
            {
                break;
            }
            importer.tokens.push_back(std::get<compiler::Token>(next));
            lexer.ConsumeToken();
        }

        importer.Parse();
        if (importer.error.empty() && importer.mainEntry == 0)
        {
            importer.error = "The shader has no main function";
        }
        if (importer.error.empty())
        {
            MainBuilder{ .importer = importer, .graph = importer.graph }.Build();
        }
        if (!importer.error.empty())
        {
            outError = importer.error;
            return std::nullopt;
        }
        AssignShaderGraphFunctions(importer.graph);
        VectorCleanup{ .graph = importer.graph, .ports = importer.ports }.Run();
        SelectAssignTargets(importer.graph);
        AssignShaderGraphScopes(importer.graph);
        DeclareLocalVariables(importer.graph);
        LayoutGraph(importer.graph);
        RouteShaderGraphLinks(importer.graph);
        return std::move(importer.graph);
    }

    static bool HasDataLoop(const ShaderGraph& graph)
    {
        std::map<int, int> state = {};
        std::function<bool(int)> visit = [&](const int id)
        {
            if (state[id] != 0)
            {
                return state[id] == 1;
            }
            state[id] = 1;
            for (const auto& link : graph.links)
            {
                if (link.toNode == id && link.toPin != "in" && visit(link.fromNode))
                {
                    return true;
                }
            }
            state[id] = 2;
            return false;
        };
        return std::ranges::any_of(graph.nodes, [&visit](const ShaderGraphNode& node) { return visit(node.id); });
    }

    void ArrangeLegacyShaderGraph(ShaderGraph& graph)
    {
        ShaderGraph arranged = CollapseReroutes(graph);
        const bool legacy = std::ranges::any_of(arranged.links, [&arranged](const ShaderGraphLink& link)
        {
            const auto from = std::ranges::find(arranged.nodes, link.fromNode, &ShaderGraphNode::id);
            const auto to = std::ranges::find(arranged.nodes, link.toNode, &ShaderGraphNode::id);
            return link.toPin == "in" && from != arranged.nodes.end() && to != arranged.nodes.end() &&
                std::ranges::contains(GetSectionPins(*from), link.fromPin) && to->parent != from->id;
        });
        if (!legacy || HasDataLoop(arranged))
        {
            return;
        }

        RenumberShaderGraph(arranged);
        AssignShaderGraphScopes(arranged);
        LayoutGraph(arranged);
        RouteShaderGraphLinks(arranged);
        graph = std::move(arranged);
    }
}

#endif
