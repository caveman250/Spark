#include "ShaderGraphImporter.h"

#if SPARK_EDITOR

#include "ShaderGraphNodes.h"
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
            const bool matrix = graph.stage == ShaderType::Vertex && uniform.type == "mat4" && uniform.flags == "internal" &&
                uniform.size.empty() && (name == "model" || name == "view" || name == "proj" || name == "inverseModel");
            if (matrix)
            {
                return { Add(Kind::Matrix, name), "value" };
            }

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

        int Declare(const std::string& flags)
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
            const int id = Add(Kind::Declare, name, { type, flags });
            Connect(value, id, "value");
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
                const auto condition = Expression();
                Expect(";");
                Expect(name);
                const std::string op = Take();
                const auto step = Expression();
                Expect(")");
                const int id = Add(Kind::For, name, { type, op });
                Connect(start, id, "start");
                Connect(condition, id, "condition");
                Connect(step, id, "step");
                Block(id, "body");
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
                return Declare("const");
            }
            if (types.contains(Peek()) && Peek(1) != "(")
            {
                return Declare("");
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
            locals.push_back(importer.Add(Kind::Declare, name, { port.type, "" }));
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
            if (first == statements.end() || Node(*first).kind != Kind::Assign || Node(*first).name != "=")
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
                return Node(id).kind == Kind::Declare && Source(id, "value") != 0;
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
            if (Node(declaration).ports.front() == "float" && Node(source).kind == Kind::Constant && Node(source).name == "int")
            {
                Node(source).name = "float";
            }

            for (const int variable : Variables(Node(declaration).name, true))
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
                return kind != Kind::Entry && kind != Kind::Output && kind != Kind::FunctionEntry && kind != Kind::Declare &&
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

    static math::Vec2 EstimateSize(const ShaderGraphNode& node, const bool statements)
    {
        const auto inputs = GetInputPins(node, statements);
        const auto outputs = GetOutputPins(node, statements);
        const auto fields = GetNodeFields(node);
        size_t characters = GetNodeTitle(node).size();
        for (const auto& [label, value] : fields)
        {
            characters = std::max(characters, label.size() + value.size() + 3);
        }
        const size_t rows = std::max(inputs.size(), outputs.size()) + std::max<size_t>(fields.size(), node.kind == Kind::Constant);
        return { std::max(130.f, static_cast<float>(characters + 2) * 8.f), 28.f + static_cast<float>(rows) * 22.f };
    }

    static int ExpressionDepth(LayoutContext& context, const int id)
    {
        int depth = 0;
        for (const auto& pin : GetInputPins(NodeAt(context, id), context.statements))
        {
            if (const auto it = context.inputs.find({ id, pin }); pin != "in" && it != context.inputs.end())
            {
                depth = std::max(depth, ExpressionDepth(context, it->second) + 1);
            }
        }
        return depth;
    }

    static void CollectColumnWidths(LayoutContext& context, const int id, const size_t level, std::vector<float>& widths)
    {
        widths.resize(std::max(widths.size(), level + 1), 0.f);
        widths[level] = std::max(widths[level], EstimateSize(NodeAt(context, id), context.statements).x);
        for (const auto& pin : GetInputPins(NodeAt(context, id), context.statements))
        {
            if (const auto it = context.inputs.find({ id, pin }); pin != "in" && it != context.inputs.end())
            {
                CollectColumnWidths(context, it->second, level + 1, widths);
            }
        }
    }

    static float PlaceExpression(LayoutContext& context, const int id, const size_t level, const std::vector<float>& columns, const float y)
    {
        auto& node = NodeAt(context, id);
        node.position = { columns[level], y };
        float bottom = y;
        for (const auto& pin : GetInputPins(node, context.statements))
        {
            if (const auto it = context.inputs.find({ id, pin }); pin != "in" && it != context.inputs.end())
            {
                bottom = PlaceExpression(context, it->second, level + 1, columns, bottom);
            }
        }
        return std::max(bottom, y + EstimateSize(node, context.statements).y + RowSpacing);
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

            std::vector<float> widths = {};
            CollectColumnWidths(context, id, 0, widths);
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
            float below = origin.y + EstimateSize(node, context.statements).y + RowSpacing;
            float expressionBottom = below;
            for (const auto& input : GetInputPins(node, context.statements))
            {
                if (const auto it = context.inputs.find({ id, input }); input != "in" && it != context.inputs.end())
                {
                    expressionBottom = PlaceExpression(context, it->second, 1, columns, expressionBottom);
                }
            }

            float right = columns[0] + widths[0] + ColumnSpacing;
            float blockTop = expressionBottom + RowSpacing;
            for (const auto* body : { "true", "false", "body" })
            {
                if (!context.next.contains({ id, body }))
                {
                    continue;
                }
                const auto extent = LayoutChain(context, id, body, { columns[0] + widths[0] + ColumnSpacing, blockTop });
                right = std::max(right, extent.x);
                blockTop = extent.y + RowSpacing;
                expressionBottom = extent.y;
            }
            x = right;
            bottom = std::max({ bottom, expressionBottom, below });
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
                const auto size = EstimateSize(node, false);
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

    static void LayoutGraph(ShaderGraph& graph)
    {
        LayoutContext context = { .graph = graph, .statements = HasStatements(graph) };
        for (const auto& link : graph.links)
        {
            if (link.toPin == "in")
            {
                context.next[{ link.fromNode, link.fromPin }] = link.toNode;
            }
            else if (graph.nodes[link.fromNode - 1].kind != Kind::Entry && graph.nodes[link.fromNode - 1].kind != Kind::FunctionEntry)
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
            const auto size = EstimateSize(node, context.statements);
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
            std::vector<float> widths = {};
            CollectColumnWidths(context, node.id, 0, widths);
            std::vector<float> columns(widths.size(), 0.f);
            float offset = 20.f;
            for (size_t level = widths.size(); level-- > 0;)
            {
                columns[level] = offset;
                offset += widths[level] + ColumnSpacing;
            }
            y = PlaceExpression(context, node.id, 0, columns, y);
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
        LayoutGraph(importer.graph);
        return std::move(importer.graph);
    }
}

#endif
