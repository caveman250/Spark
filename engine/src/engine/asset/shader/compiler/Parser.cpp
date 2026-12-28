#include "Parser.h"
#include "engine/asset/shader/ast/AnonymousScopeNode.h"
#include "engine/asset/shader/ast/BinaryExpressionNode.h"
#include "engine/asset/shader/ast/ConstantNode.h"
#include "engine/asset/shader/ast/ElseNode.h"
#include "engine/asset/shader/ast/EndOfExpressionNode.h"
#include "engine/asset/shader/ast/ForLoopNode.h"
#include "engine/asset/shader/ast/FunctionNodes.h"
#include "engine/asset/shader/ast/IfNode.h"
#include "engine/asset/shader/ast/InputPortNode.h"
#include "engine/asset/shader/ast/MainNode.h"
#include "engine/asset/shader/ast/Mat3Node.h"
#include "engine/asset/shader/ast/Operators.h"
#include "engine/asset/shader/ast/OutputPortNode.h"
#include "engine/asset/shader/ast/PropertyAccessNode.h"
#include "engine/asset/shader/ast/TextureSampleNode.h"
#include "engine/asset/shader/ast/Types.h"
#include "engine/asset/shader/ast/TypeUtil.h"
#include "engine/asset/shader/ast/VariableDeclarationNode.h"
#include "engine/asset/shader/ast/VariableReferenceNode.h"
#include "engine/asset/shader/ast/Vec2Node.h"
#include "engine/asset/shader/ast/Vec3Node.h"
#include "engine/asset/shader/ast/Vec4Node.h"
#include "engine/asset/shader/ast/IVecNode.h"
#include "engine/asset/shader/ast/FunctionNode.h"

namespace se::asset::shader::compiler
{
    Parser::Parser(Lexer lexer)
        : m_Lexer(std::move(lexer))
    {
    }

    std::variant<Shader, ParseError> Parser::Parse()
    {
        ParseError error;
        Token shaderTypeToken;
        if (!ExpectedGetAndConsume({TokenType::Builtin}, {"SSL_VERTEX", "SSL_FRAGMENT"}, shaderTypeToken, error))
        {
            return error;
        }

        if (shaderTypeToken.value == "SSL_VERTEX")
        {
            m_Shader.SetType(ShaderType::Vertex);
        }
        else
        {
            m_Shader.SetType(ShaderType::Fragment);
        }

        while (!m_Lexer.Finished())
        {
            auto nextToken = m_Lexer.PeekToken();
            if (std::holds_alternative<Token>(nextToken))
            {
                Token token = std::get<Token>(nextToken);

                switch (token.type)
                {
                case TokenType::Builtin:
                    m_Lexer.ConsumeToken();
                    ast::AstType builtinType;
                    if (!ProcessBuiltin(token, builtinType, error))
                    {
                        return error;
                    }
                    break;
                case TokenType::Identifier:
                    ast::AstType type;
                    if (!ProcessExpression(type, error))
                    {
                        return error;
                    }
                    break;
                case TokenType::NumericLiteral:
                    m_Lexer.ConsumeToken();
                    if (!ProcessNumericLiteral(token, error))
                    {
                        return error;
                    }
                    break;
                case TokenType::StringLiteral:
                    m_Lexer.ConsumeToken();
                    if (!ProcessStringLiteral(token, error))
                    {
                        return error;
                    }
                    break;
                case TokenType::Syntax:
                    m_Lexer.ConsumeToken();
                    if (!ProcessSyntax(token, error))
                    {
                        return error;
                    }
                    break;
                default:
                    return ParseError{token.line, token.pos, std::format("Unexpected token {}", token.value)};
                }
            }
            else if (!m_Lexer.Finished())
            {
                return ParseError{m_Lexer.GetLine(), 0, std::get<std::string>(nextToken)};
            }
        }

        if (m_Shader.ScopeDepth() > 0)
        {
            return ParseError{0, 0, "Missing closing '}'"};
        }

        return m_Shader;
    }

    bool Parser::ProcessVec2(const Token&, ParseError& outError)
    {
        Token nextToken;
        if (!ExpectedGetAndConsume({TokenType::Syntax}, {"("}, nextToken, outError))
        {
            return false;
        }

        auto vec2 = m_Shader.AddNode<ast::Vec2Node>();
        m_Shader.PushScope(vec2);
        int componentsAccountedFor = 0;
        while (componentsAccountedFor < 2)
        {
            ast::AstType argType;
            if (!ProcessExpression(argType, outError))
            {
                return false;
            }

            switch (argType)
            {
            case ast::AstType::Int:
            case ast::AstType::Float:
                componentsAccountedFor++;
                break;
            case ast::AstType::Vec2:
            case ast::AstType::IVec2:
                componentsAccountedFor += 2;
                break;
            default:
                outError = {
                    nextToken.line, nextToken.pos,
                    std::format("Unexpected type {}", ast::TypeUtil::TypeToGlsl(argType))
                };
                return false;
                break;
            }

            if (componentsAccountedFor < 2)
            {
                if (!ExpectedGetAndConsume({TokenType::Syntax}, {","}, nextToken, outError))
                {
                    return false;
                }
            }
        }

        if (!ExpectedGetAndConsume({TokenType::Syntax}, {")"}, nextToken, outError))
        {
            return false;
        }

        m_Shader.PopScope();

        return true;
    }

    bool Parser::ProcessVec3(const Token&, ParseError& outError)
    {
        Token nextToken;
        if (!ExpectedGetAndConsume({TokenType::Syntax}, {"("}, nextToken, outError))
        {
            return false;
        }

        auto vec3 = m_Shader.AddNode<ast::Vec3Node>();
        m_Shader.PushScope(vec3);
        int componentsAccountedFor = 0;
        while (componentsAccountedFor < 3)
        {
            ast::AstType argType;
            if (!ProcessExpression(argType, outError))
            {
                return false;
            }

            switch (argType)
            {
            case ast::AstType::Int:
            case ast::AstType::Float:
                componentsAccountedFor++;
                break;
            case ast::AstType::Vec2:
            case ast::AstType::IVec2:
                componentsAccountedFor += 2;
                break;
            case ast::AstType::Vec3:
            case ast::AstType::IVec3:
            case ast::AstType::Vec4:
            case ast::AstType::IVec4:
                componentsAccountedFor += 3;
                break;
            case ast::AstType::Mat4:
            {
                Token token;
                if (!ExpectedGet({TokenType::Syntax}, {"*"}, token, outError))
                {
                    return false;
                }
                break;
            }
            default:
                outError = {
                    nextToken.line, nextToken.pos,
                    std::format("Unexpected type {}", ast::TypeUtil::TypeToGlsl(argType))
                };
                return false;
            }

            if (componentsAccountedFor < 3)
            {
                if (!ExpectedGetAndConsume({TokenType::Syntax}, {",", "*", "/"}, nextToken, outError))
                {
                    return false;
                }
            }
        }

        if (!ExpectedGetAndConsume({TokenType::Syntax}, {")"}, nextToken, outError))
        {
            return false;
        }

        m_Shader.PopScope();

        return true;
    }

    bool Parser::ProcessVec4(const Token&, ParseError& outError)
    {
        Token nextToken;
        if (!ExpectedGetAndConsume({TokenType::Syntax}, {"("}, nextToken, outError))
        {
            return false;
        }

        auto vec4 = m_Shader.AddNode<ast::Vec4Node>();
        m_Shader.PushScope(vec4);
        int componentsAccountedFor = 0;
        while (componentsAccountedFor < 4)
        {
            ast::AstType argType;
            if (!ProcessExpression(argType, outError))
            {
                return false;
            }

            switch (argType)
            {
            case ast::AstType::Int:
            case ast::AstType::Float:
                componentsAccountedFor++;
                break;
            case ast::AstType::Vec2:
            case ast::AstType::IVec2:
                componentsAccountedFor += 2;
                break;
            case ast::AstType::Vec3:
            case ast::AstType::IVec3:
                componentsAccountedFor += 3;
                break;
            case ast::AstType::Vec4:
            case ast::AstType::IVec4:
                componentsAccountedFor += 4;
                break;
            default:
                outError = {
                    nextToken.line, nextToken.pos,
                    std::format("Unexpected type {}", ast::TypeUtil::TypeToGlsl(argType))
                };
                return false;
            }

            if (componentsAccountedFor < 4)
            {
                if (!ExpectedGetAndConsume({TokenType::Syntax}, {","}, nextToken, outError))
                {
                    return false;
                }
            }
        }

        if (!ExpectedGetAndConsume({TokenType::Syntax}, {")"}, nextToken, outError))
        {
            return false;
        }

        m_Shader.PopScope();

        return true;
    }

    bool Parser::ProcessMat3(const Token&,
        ParseError& outError)
    {
        Token nextToken;
        if (!ExpectedGetAndConsume({TokenType::Syntax}, {"("}, nextToken, outError))
        {
            return false;
        }

        auto vec4 = m_Shader.AddNode<ast::Mat3Node>();
        m_Shader.PushScope(vec4);
        int componentsAccountedFor = 0;
        while (componentsAccountedFor < 9)
        {
            ast::AstType argType;
            if (!ProcessExpression(argType, outError))
            {
                return false;
            }

            switch (argType)
            {
                case ast::AstType::Int:
                case ast::AstType::Float:
                    componentsAccountedFor++;
                    break;
                case ast::AstType::Vec2:
                case ast::AstType::IVec2:
                    componentsAccountedFor += 2;
                    break;
                case ast::AstType::Vec3:
                case ast::AstType::IVec3:
                    componentsAccountedFor += 3;
                    break;
                case ast::AstType::Vec4:
                case ast::AstType::IVec4:
                    componentsAccountedFor += 4;
                    break;
                case ast::AstType::Mat3:
                case ast::AstType::Mat4:
                    componentsAccountedFor += 9;
                    break;
                default:
                    outError = {
                        nextToken.line, nextToken.pos,
                        std::format("Unexpected type {}", ast::TypeUtil::TypeToGlsl(argType))
                    };
                    return false;
            }

            if (componentsAccountedFor < 9)
            {
                if (!ExpectedGetAndConsume({TokenType::Syntax}, {","}, nextToken, outError))
                {
                    return false;
                }
            }
        }

        if (!ExpectedGetAndConsume({TokenType::Syntax}, {")"}, nextToken, outError))
        {
            return false;
        }

        m_Shader.PopScope();

        return true;
    }

    bool Parser::ProcessIVec(const int size, ParseError& outError)
    {
        Token nextToken;
        if (!ExpectedGetAndConsume({TokenType::Syntax}, {"("}, nextToken, outError))
        {
            return false;
        }

        auto node = m_Shader.AddNode<ast::IVecNode>(size);
        m_Shader.PushScope(node);
        int componentsAccountedFor = 0;
        while (componentsAccountedFor < size)
        {
            ast::AstType argType;
            if (!ProcessExpression(argType, outError))
            {
                return false;
            }

            switch (argType)
            {
                case ast::AstType::Int:
                case ast::AstType::Float:
                    componentsAccountedFor++;
                    break;
                case ast::AstType::Vec2:
                case ast::AstType::IVec2:
                    componentsAccountedFor += 2;
                    break;
                case ast::AstType::Vec3:
                case ast::AstType::IVec3:
                    componentsAccountedFor += 3;
                    break;
                case ast::AstType::Vec4:
                case ast::AstType::IVec4:
                    componentsAccountedFor += 4;
                    break;
                default:
                    outError = {
                        nextToken.line, nextToken.pos,
                        std::format("Unexpected type {}", ast::TypeUtil::TypeToGlsl(argType))
                    };
                    return false;
            }

            if (componentsAccountedFor < size)
            {
                if (!ExpectedGetAndConsume({TokenType::Syntax}, {","}, nextToken, outError))
                {
                    return false;
                }
            }
        }

        if (!ExpectedGetAndConsume({TokenType::Syntax}, {")"}, nextToken, outError))
        {
            return false;
        }

        m_Shader.PopScope();

        return true;
    }

    bool Parser::ProcessBuiltin(const Token& token, ast::AstType& returnType, ParseError& outError)
    {
        returnType = ast::AstType::Invalid;

        bool isPossibleVariableDec = ast::TypeUtil::GlslToType(token.value) != ast::AstType::Invalid;
        if (isPossibleVariableDec)
        {
            auto peek = m_Lexer.PeekToken();
            if (std::holds_alternative<Token>(peek))
            {
                auto nextToken = std::get<Token>(peek);
                if (nextToken.type == TokenType::Identifier)
                {
                    peek = m_Lexer.PeekTokenAt(1);
                    if (std::holds_alternative<Token>(peek))
                    {
                        auto lookahead = std::get<Token>(peek);
                        if (lookahead.type == TokenType::Syntax)
                        {
                            if (lookahead.value == "=" || lookahead.value == ";")
                            {
                                return ProcessVariableDeclaration(token, false, outError);
                            }
                            else if (lookahead.value == "(")
                            {
                                returnType = ast::TypeUtil::GlslToType(token.value);
                                return ProcessFunctionDeclaration(token, outError);
                            }
                        }
                    }
                }
            }
        }

        if (token.value == "void")
        {
            returnType = ast::AstType::Void;
            return ProcessFunctionDeclaration(token, outError);
        }
        else if (token.value == "vec2")
        {
            returnType = ast::AstType::Vec2;
            return ProcessVec2(token, outError);
        }
        else if (token.value == "vec3")
        {
            returnType = ast::AstType::Vec3;
            return ProcessVec3(token, outError);
        }
        else if (token.value == "vec4")
        {
            returnType = ast::AstType::Vec4;
            return ProcessVec4(token, outError);
        }
        else if (token.value == "ivec2")
        {
            returnType = ast::AstType::IVec2;
            return ProcessIVec(2, outError);
        }
        else if (token.value == "ivec3")
        {
            returnType = ast::AstType::IVec3;
            return ProcessIVec(3, outError);
        }
        else if (token.value == "ivec4")
        {
            returnType = ast::AstType::IVec4;
            return ProcessIVec(4, outError);
        }
        else if (token.value == "mat3")
        {
            returnType = ast::AstType::Mat3;
            return ProcessMat3(token, outError);
        }
        else if (token.value == "port")
        {
            return ProcessPortDeclaration(token, returnType, outError);
        }
        else if (token.value == "uniform")
        {
            return ProcessUniformDeclaration(token, returnType, outError);
        }
        else if (token.value == "setting")
        {
            return ProcessSettingDeclaration(token, returnType, outError);
        }
        else if (token.value == "texture")
        {
            returnType = ast::AstType::Vec4;
            return ProcessTextureRead(token, false, outError);
        }
        else if (token.value == "textureCompare")
        {
            returnType = ast::AstType::Float;
            return ProcessTextureRead(token, true, outError);
        }
        else if (token.value == "textureCompareCube")
        {
            returnType = ast::AstType::Float;
            return ProcessTextureRead(token, true, outError);
        }
        else if (token.value == "length")
        {
            returnType = ast::AstType::Float;
            return ProcessFunc<ast::LengthNode>(token,
                outError,
                std::array {
                    ast::AstType::Int | ast::AstType::Float | ast::AstType::Vec2 | ast::AstType::Vec3 | ast::AstType::Vec4
                });
        }
        else if (token.value == "normalize")
        {
            return ProcessFuncVariableReturn<ast::NormalizeNode>(token,
                        returnType,
                        outError,
                        std::array {
                            ast::AstType::Int | ast::AstType::Float | ast::AstType::Vec2 | ast::AstType::Vec3 | ast::AstType::Vec4
                        });
        }
        else if (token.value == "smoothstep")
        {
            return ProcessFuncVariableReturn<ast::SmoothstepNode>(token,
                        returnType,
                        outError,
                        std::array {
                            ast::AstType::Float | ast::AstType::Vec2 | ast::AstType::Vec3 | ast::AstType::Vec4,
                            ast::AstType::Float | ast::AstType::Vec2 | ast::AstType::Vec3 | ast::AstType::Vec4,
                            ast::AstType::Float | ast::AstType::Vec2 | ast::AstType::Vec3 | ast::AstType::Vec4
                        });
        }
        else if (token.value == "clamp")
        {
            return ProcessFuncVariableReturn<ast::ClampNode>(token,
                        returnType,
                        outError,
                        std::array {
                            ast::AstType::Float | ast::AstType::Int,
                            ast::AstType::Float | ast::AstType::Int,
                            ast::AstType::Float | ast::AstType::Int,
                        });
        }
        else if (token.value == "dot")
        {
            returnType = ast::AstType::Float;
            return ProcessFunc<ast::DotNode>(token,
                outError,
                std::array {
                    ast::AstType::Vec2 | ast::AstType::Vec3 | ast::AstType::Vec4,
                    ast::AstType::Vec2 | ast::AstType::Vec3 | ast::AstType::Vec4
                });
        }
        else if (token.value == "reflect")
        {
            return ProcessFuncVariableReturn<ast::ReflectNode>(token,
                    returnType,
                    outError,
                    std::array {
                        ast::AstType::Vec2 | ast::AstType::Vec3 | ast::AstType::Vec4,
                        ast::AstType::Vec2 | ast::AstType::Vec3 | ast::AstType::Vec4,
                    });
        }
        else if (token.value == "pow")
        {
            returnType = ast::AstType::Float;
            return ProcessFunc<ast::PowNode>(token,
                outError,
                std::array {
                    ast::AstType::Int | ast::AstType::Float,
                    ast::AstType::Int | ast::AstType::Float
                });
        }
        else if (token.value == "for")
        {
            returnType = ast::AstType::Void;
            return ProcessForLoop(outError);
        }
        else if (token.value == "if")
        {
            returnType = ast::AstType::Void;
            return ProcessIfStatement(outError);
        }
        else if (token.value == "else")
        {
            returnType = ast::AstType::Void;
            return ProcessElseStatement(outError);
        }
        else if (token.value == "dfdx")
        {
            returnType = ast::AstType::Float;
            return ProcessFunc<ast::DFDXNode>(token,
                outError,
                std::array {
                    ast::AstType::Int | ast::AstType::Float
                });
        }
        else if (token.value == "dfdy")
        {
            returnType = ast::AstType::Float;
            return ProcessFunc<ast::DFDYNode>(token,
                outError,
                std::array {
                    ast::AstType::Int | ast::AstType::Float
                });
        }
        else if (token.value == "mod")
        {
            return ProcessFuncVariableReturn<ast::ModNode>(token,
                    returnType,
                    outError,
                    std::array {
                        ast::AstType::Float | ast::AstType::Vec2 | ast::AstType::Vec3 | ast::AstType::Vec4,
                        ast::AstType::Float | ast::AstType::Vec2 | ast::AstType::Vec3 | ast::AstType::Vec4,
                    });
        }
        else if (token.value == "abs")
        {
            return ProcessFuncVariableReturn<ast::AbsNode>(token,
                    returnType,
                    outError,
                    std::array {
                        ast::AstType::Float | ast::AstType::Vec2 | ast::AstType::Vec3 | ast::AstType::Vec4
                    });
        }
        else if (token.value == "fwidth")
        {
            return ProcessFuncVariableReturn<ast::FWidthNode>(token,
                    returnType,
                    outError,
                    std::array {
                        ast::AstType::Float | ast::AstType::Vec2
                    });
        }
        else if (token.value == "inverse")
        {
            return ProcessFuncVariableReturn<ast::InverseNode>(token,
                    returnType,
                    outError,
                    std::array {
                        ast::AstType::Mat3 | ast::AstType::Mat4
                    });
        }
        else if (token.value == "min")
        {
            return ProcessFuncVariableReturn<ast::MinNode>(token,
                    returnType,
                    outError,
                    std::array {
                        ast::AstType::Float,
                        ast::AstType::Float
                    });
        }
        else if (token.value == "max")
        {
            return ProcessFuncVariableReturn<ast::MaxNode>(token,
                     returnType,
                     outError,
                     std::array {
                         ast::AstType::Float,
                         ast::AstType::Float
                     });
        }
        else if (token.value == "sqrt")
        {
            returnType = ast::AstType::Float;
            return ProcessFunc<ast::SqrtNode>(token,
                      outError,
                      std::array {
                          ast::AstType::Float,
                      });
        }
        else if (token.value == "atan2")
        {
            returnType = ast::AstType::Float;
            return ProcessFunc<ast::Atan2Node>(token,
                      outError,
                      std::array {
                          ast::AstType::Float,
                          ast::AstType::Float,
                      });
        }
        else if (token.value == "fract")
        {
            returnType = ast::AstType::Float;
            return ProcessFunc<ast::FractNode>(token,
                      outError,
                      std::array {
                          ast::AstType::Float,
                      });
        }
        else if (token.value == "step")
        {
            returnType = ast::AstType::Float;
            return ProcessFunc<ast::StepNode>(token,
                      outError,
                      std::array {
                          ast::AstType::Float,
                          ast::AstType::Float,
                      });
        }
        else if (token.value == "lerp")
        {
            return ProcessFuncVariableReturn<ast::LerpNode>(token,
                        returnType,
                      outError,
                      std::array {
                          ast::AstType::Float | ast::AstType::Vec2 | ast::AstType::Vec3 | ast::AstType::Vec4,
                          ast::AstType::Float | ast::AstType::Vec2 | ast::AstType::Vec3 | ast::AstType::Vec4,
                          ast::AstType::Float
                      });
        }
        else if (token.value == "transpose")
        {
            return ProcessFuncVariableReturn<ast::TransposeNode>(token,
                        returnType,
                      outError,
                      std::array {
                          ast::AstType::Mat3 | ast::AstType::Mat4
                      });
        }
        else if (token.value == "const")
        {
            Token typeToken;
            if (!ExpectedGetAndConsume({TokenType::Builtin}, ast::TypeUtil::GetTypeStrings(), typeToken, outError))
            {
                return false;
            }
            returnType = ast::TypeUtil::GlslToType(typeToken.value);
            return ProcessVariableDeclaration(typeToken, true, outError);
        }
        else if (token.value == "return")
        {
            returnType = ast::AstType::Void;
            return ProcessReturnStatement(outError);
        }

        outError = {token.line, token.pos, std::format("Unexpected token {}", token.value)};
        return false;
    }

    bool Parser::ProcessNumericLiteral(const Token& token, ParseError&)
    {
        if (IsInteger(token.value))
        {
            m_Shader.AddNode<ast::ConstantNode<int>>(std::stoi(token.value));
        }
        else
        {
            m_Shader.AddNode<ast::ConstantNode<float>>(std::stof(token.value));

            auto peek = m_Lexer.PeekToken();
            if (std::holds_alternative<Token>(peek))
            {
                auto nextToken = std::get<Token>(peek);
                if (nextToken.value == "f")
                {
                    m_Lexer.ConsumeToken();
                }
            }
        }
        return true;
    }

    bool Parser::ProcessStringLiteral(const Token& token, ParseError& outError)
    {
        outError.error = "String literals not supported.";
        outError.line = token.line;
        outError.pos = token.pos;

        return false;
    }

    bool Parser::ProcessSyntax(const Token& token, ParseError& outError)
    {
        if (token.value == "}")
        {
            if (m_Shader.ScopeDepth() == 0)
            {
                outError = {token.line, token.pos, "Unexpected '}'"};
                return false;
            }
            m_Shader.PopScope();
            return true;
        }
        else if (token.value == "{")
        {
            auto scope = m_Shader.AddNode<ast::AnonymousScopeNode>();
            m_Shader.PushScope(scope);
            return true;
        }
        else if (token.value == ";")
        {
            m_Shader.AddNode<ast::EndOfExpressionNode>();
            return true;
        }
        else
        {
            outError = {token.line, token.pos, std::format("Parser::ProcessSyntax - unhandled token {}", token.value)};
            return false;
        }
    }

    bool Parser::ProcessPortDeclaration(const Token&, ast::AstType& returnType, ParseError& outError)
    {
        if (!ExpectAndConsume({TokenType::Syntax}, {"("}, outError))
        {
            return false;
        }

        Token portName;
        if (!ExpectedGetAndConsume({TokenType::Identifier}, {}, portName, outError))
        {
            return false;
        }

        if (!ExpectAndConsume({TokenType::Syntax}, {")"}, outError))
        {
            return false;
        }

        Token direction;
        if (!ExpectedGetAndConsume({TokenType::Builtin}, {"in", "out"}, direction, outError))
        {
            return false;
        }
        bool in = direction.value == "in";

        Token typeToken;
        if (!ExpectedGetAndConsume({TokenType::Builtin}, {"float", "vec2", "vec3", "vec4", "ivec2", "ivec3", "ivec4"}, typeToken, outError))
        {
            return false;
        }
        ast::AstType type = ast::TypeUtil::GlslToType(typeToken.value);
        returnType = type;

        auto var = ast::Variable(type, 0);
        if (Peek({TokenType::Syntax}, {"["}))
        {
            //array
            if (!ExpectAndConsume({TokenType::Syntax}, {"["}, outError))
            {
                return false;
            }

            Token sizeArg;
            if (!ExpectedGetAndConsume({TokenType::Identifier, TokenType::NumericLiteral}, {}, sizeArg, outError))
            {
                return false;
            }

            if (sizeArg.type == TokenType::NumericLiteral)
            {
                var.arraySizeConstant = std::stoi(sizeArg.value);
            }
            else
            {
                var.arraySizeVariable = sizeArg.value;
            }

            if (!ExpectAndConsume({TokenType::Syntax}, {"]"}, outError))
            {
                return false;
            }
        }

        Token nameToken;
        if (!ExpectedGetAndConsume({TokenType::Identifier}, {}, nameToken, outError))
        {
            return false;
        }
        std::string name = nameToken.value;

        if (!ExpectAndConsume({TokenType::Syntax}, {";"}, outError))
        {
            return false;
        }

        const auto& ports = m_Shader.GetInputPorts();
        const auto& outPorts = m_Shader.GetOutputPorts();
        const auto samePort = [&portName](const auto& port) { return port.second->GetPortName() == portName.value; };
        if (in ? std::ranges::any_of(ports, samePort) : std::ranges::any_of(outPorts, samePort))
        {
            outError = {portName.line, portName.pos, std::format("Port {} is declared twice", portName.value)};
            return false;
        }

        if (in)
        {
            m_Shader.AddInputPort(std::make_shared<ast::InputPortNode>(portName.value, var, name));
        }
        else
        {
            m_Shader.AddOutputPort(std::make_shared<ast::OutputPortNode>(portName.value, var, name));
        }

        return true;
    }

    bool Parser::ProcessUniformDeclaration(const Token&, ast::AstType& returnType, ParseError& outError)
    {
        bool internal = false;
        bool shared = false;
        if (Peek({TokenType::Builtin }, { "internal" }))
        {
            internal = true;
            m_Lexer.ConsumeToken();
        }
        else if (Peek({TokenType::Builtin }, { "shared" }))
        {
            internal = true;
            shared = true;
            m_Lexer.ConsumeToken();
        }
        Token typeToken;
        if (!ExpectedGetAndConsume({TokenType::Builtin}, ast::TypeUtil::GetTypeStrings(), typeToken,
                                   outError))
        {
            return false;
        }
        ast::AstType type = ast::TypeUtil::GlslToType(typeToken.value);
        returnType = type;

        Token nameToken;
        if (!ExpectedGetAndConsume({TokenType::Identifier}, {}, nameToken, outError))
        {
            return false;
        }
        std::string name = nameToken.value;

        auto var = ast::Variable(type, 0);
        if (Peek({TokenType::Syntax}, {"["}))
        {
            //array
            if (!ExpectAndConsume({TokenType::Syntax}, {"["}, outError))
            {
                return false;
            }

            Token sizeArg;
            if (!ExpectedGetAndConsume({TokenType::Identifier, TokenType::NumericLiteral}, {}, sizeArg, outError))
            {
                return false;
            }

            if (sizeArg.type == TokenType::NumericLiteral)
            {
                var.arraySizeConstant = std::stoi(sizeArg.value);
            }
            else
            {
                var.arraySizeVariable = sizeArg.value;
            }

            if (!ExpectAndConsume({TokenType::Syntax}, {"]"}, outError))
            {
                return false;
            }
        }

        if (!ExpectAndConsume({TokenType::Syntax}, {";"}, outError))
        {
            return false;
        }

        std::string temp;
        if (!m_Shader.AddUniform(name, var, internal, shared, temp))
        {
            outError = {nameToken.line, nameToken.pos, temp.data()};
            return false;
        }

        return true;
    }

    bool Parser::ProcessSettingDeclaration(const Token&, ast::AstType& returnType, ParseError& outError)
    {
        bool internal = false;
        if (Peek({TokenType::Builtin }, { "internal" }))
        {
            internal = true;
            m_Lexer.ConsumeToken();
        }

        Token typeToken;
        if (!ExpectedGetAndConsume({TokenType::Builtin}, ast::TypeUtil::GetTypeStrings(), typeToken,
                                   outError))
        {
            return false;
        }
        ast::AstType type = ast::TypeUtil::GlslToType(typeToken.value);
        returnType = type;

        Token nameToken;
        if (!ExpectedGetAndConsume({TokenType::Identifier}, {}, nameToken, outError))
        {
            return false;
        }
        std::string name = nameToken.value;

        if (!ExpectAndConsume({TokenType::Syntax}, {";"}, outError))
        {
            return false;
        }

        std::string temp;
        if (!m_Shader.AddSetting(name, ast::Variable(type, 0), internal, temp))
        {
            outError = {nameToken.line, nameToken.pos, temp.data()};
            return false;
        }

        return true;
    }

    bool Parser::Peek(int offset, const std::vector<TokenType>& allowedTypes,
                      const std::vector<std::string>& allowedValues)
    {
        Token token;
        return Peek(offset, allowedTypes, allowedValues, token);
    }

    bool Parser::Peek(const std::vector<TokenType>& allowedTypes, const std::vector<std::string>& allowedValues)
    {
        return Peek(0, allowedTypes, allowedValues);
    }

    bool Parser::Peek(const std::vector<TokenType>& allowedTypes, const std::vector<std::string>& allowedValues, Token& outToken)
    {
        return Peek(0, allowedTypes, allowedValues, outToken);
    }

    bool Parser::Peek(int offset, const std::vector<TokenType>& allowedTypes,
        const std::vector<std::string>& allowedValues, Token& outToken)
    {
        auto peek = m_Lexer.PeekTokenAt(offset);
        if (!std::holds_alternative<Token>(peek))
        {
            return false;
        }

        outToken = std::get<Token>(peek);
        return (allowedTypes.empty() || std::ranges::contains(allowedTypes, outToken.type)) &&
            (allowedValues.empty() || std::ranges::contains(allowedValues, outToken.value));
    }

    bool Parser::IsNextTokenBinaryOperator()
    {
        return Peek({ TokenType::Syntax }, { "*", "/", "-", "+", "*=", "/=", "-=", "+="});
    }

    bool Parser::ProcessFunctionDeclaration(const Token& returnTypeToken, ParseError& outError)
    {
        Token nameToken;
        if (!ExpectedGetAndConsume({TokenType::Identifier}, {}, nameToken, outError))
        {
            return false;
        }

        bool isMain = nameToken.value == "main";
        if (isMain)
        {
            if (m_Shader.IsMainDeclared())
            {
                outError = {nameToken.line, nameToken.pos, "encountered second declaration of main!"};
                return false;
            }
            else if (m_Shader.ScopeDepth() > 0)
            {
                outError = {nameToken.line, nameToken.pos, "main must be declared in the root scope of the shader"};
                return false;
            }
        }
        else if (m_Shader.ScopeDepth() > 0)
        {
            outError = {nameToken.line, nameToken.pos, "Functions must be declared in the root scope of the shader"};
            return false;
        }

        if (!ExpectAndConsume({TokenType::Syntax}, {"("}, outError))
        {
            return false;
        }

        std::vector<ast::FunctionParam> params;
        while (!Peek({TokenType::Syntax}, {")"}))
        {
            if (isMain)
            {
                outError = {nameToken.line, nameToken.pos, "function arguments not supported for main"};
                return false;
            }

            Token paramTypeToken;
            if (!ExpectedGetAndConsume({TokenType::Builtin}, ast::TypeUtil::GetTypeStrings(), paramTypeToken, outError))
            {
                return false;
            }

            Token paramNameToken;
            if (!ExpectedGetAndConsume({TokenType::Identifier}, {}, paramNameToken, outError))
            {
                return false;
            }

            ast::AstType paramType = ast::TypeUtil::GlslToType(paramTypeToken.value);
            params.push_back({paramNameToken.value, ast::Variable(paramType, 0)});

            if (!Peek({TokenType::Syntax}, {")"}))
            {
                if (!ExpectAndConsume({TokenType::Syntax}, {","}, outError))
                {
                    return false;
                }
            }
        }

        if (!ExpectAndConsume({TokenType::Syntax}, {")"}, outError))
        {
            return false;
        }

        if (!ProcessEndOfFunctionDeclaration(nameToken, outError))
        {
            return false;
        }

        if (isMain)
        {
            auto main = m_Shader.AddNode<ast::MainNode>();
            m_Shader.PushScope(main);
        }
        else
        {
            ast::AstType returnType = ast::TypeUtil::GlslToType(returnTypeToken.value);
            std::string regError;
            if (!m_Shader.RegisterFunction(nameToken.value, {returnType, params}, regError))
            {
                outError = {nameToken.line, nameToken.pos, regError};
                return false;
            }

            auto funcNode = m_Shader.AddNode<ast::FunctionNode>(nameToken.value, returnType, params);
            m_Shader.PushScope(funcNode);

            // Register parameters into the function scope so body expressions resolve them
            for (const auto& param : params)
            {
                std::string varError;
                if (!m_Shader.RecordVariableForScope(param.name, param.var, varError))
                {
                    outError = {nameToken.line, nameToken.pos, varError};
                    return false;
                }
            }
        }

        return true;
    }

    bool Parser::ProcessVariableDeclaration(const Token& token, bool isConst, ParseError& outError)
    {
        Token nameToken;
        if (!ExpectedGet({TokenType::Identifier}, {}, nameToken, outError))
        {
            return false;
        }

        ast::AstType declarationType = ast::TypeUtil::GlslToType(token.value);
        auto varDeclNode = m_Shader.AddNode<ast::VariableDeclarationNode>(nameToken.value, ast::Variable(declarationType, 0), isConst);

        std::string error;
        if (!m_Shader.RecordVariableForScope(nameToken.value, ast::Variable(declarationType, 0), error))
        {
            outError = {nameToken.line, nameToken.pos, error.data()};
            return false;
        }

        m_Lexer.ConsumeToken(); // consume nameToken

        // Handle uninitialized declarations like: float x;
        if (Peek({TokenType::Syntax}, {";"}))
        {
            return true;
        }

        if (!ExpectAndConsume({TokenType::Syntax}, {"="}, outError))
        {
            return false;
        }

        m_Shader.PushScope(varDeclNode);
        ast::AstType expressionType;
        if (!ProcessExpression(expressionType, outError))
        {
            m_Shader.PopScope();
            return false;
        }
        m_Shader.PopScope();

        if (declarationType != expressionType)
        {
            outError = {token.line, token.pos, std::format("Cannot assign value of type {} to {}", token.value, ast::TypeUtil::TypeToGlsl(expressionType))};
            return false;
        }

        return true;
    }

    bool Parser::ProcessEndOfFunctionDeclaration(const Token&, ParseError& outError)
    {
        if (!ExpectAndConsume({TokenType::Syntax}, {"{"}, outError))
        {
            return false;
        }

        return true;
    }

    bool Parser::Expect(const std::vector<TokenType>& allowedTypes, const std::vector<std::string>& allowedValues,
                        ParseError& outError)
    {
        auto peek = m_Lexer.PeekToken();
        if (!std::holds_alternative<Token>(peek))
        {
            outError = {0, 0, "Unexpected End of File!"};
            return false;
        }

        auto token = std::get<Token>(peek);
        bool result = std::ranges::contains(allowedTypes, token.type) &&
            (allowedValues.empty() || std::ranges::contains(allowedValues, token.value));
        if (!result)
        {
            outError = {token.line, token.pos, std::format("Unexpected token: {}", token.value)};
        }

        return result;
    }

    bool Parser::ExpectedGet(const std::vector<TokenType>& allowedTypes, const std::vector<std::string>& allowedValues,
        Token& token, ParseError& outError)
    {
        if (!Expect(allowedTypes, allowedValues, outError))
        {
            return false;
        }
        token = std::get<Token>(m_Lexer.PeekToken());
        return true;
    }

    bool Parser::ExpectedGetAndConsume(const std::vector<TokenType>& allowedTypes,
                                       const std::vector<std::string>& allowedValues, Token& token,
                                       ParseError& outError)
    {
        if (!ExpectedGet(allowedTypes, allowedValues, token, outError))
        {
            return false;
        }
        m_Lexer.ConsumeToken();
        return true;
    }

    bool Parser::ExpectAndConsume(const std::vector<TokenType>& allowedTypes,
                                  const std::vector<std::string>& allowedValues, ParseError& outError)
    {
        if (!Expect(allowedTypes, allowedValues, outError))
        {
            return false;
        }

        m_Lexer.ConsumeToken();
        return true;
    }

    bool Parser::IsInteger(const std::string& value)
    {
        for (char i : value)
        {
            if (!std::isdigit(i))
            {
                return false;
            }
        }

        return true;
    }

    bool Parser::EnsureInteger(const std::string& value, ParseError& outError)
    {
        if (!IsInteger(value))
        {
            outError = {0, 0, std::format("Unexpected character {} while parsing integral value.", value)};
            return false;
        }

        return true;
    }

    static int GetOperatorPrecedence(ast::OperatorType op)
    {
        switch (op)
        {
        case ast::OperatorType::Multiply:
        case ast::OperatorType::Divide:
            return 6;
        case ast::OperatorType::Add:
        case ast::OperatorType::Subtract:
            return 5;
        case ast::OperatorType::Less:
        case ast::OperatorType::LessEquals:
        case ast::OperatorType::Greater:
        case ast::OperatorType::GreaterEquals:
        case ast::OperatorType::Compare:
            return 4;
        case ast::OperatorType::And: // adjust if named differently in Operators.h
            return 3;
        case ast::OperatorType::Or:  // adjust if named differently in Operators.h
            return 2;
        case ast::OperatorType::Equals:
        case ast::OperatorType::AddEquals:
        case ast::OperatorType::SubtractEquals:
        case ast::OperatorType::MultiplyEquals:
        case ast::OperatorType::DivideEquals:
            return 1;
        default:
            return 0;
        }
    }

    bool Parser::ProcessExpression(ast::AstType& outType, ParseError& outError)
    {
        auto parsePrimary = [&](ast::AstType& primaryType) -> bool
        {
            if (Peek({ TokenType::Syntax }, {"("}))
            {
                m_Lexer.ConsumeToken();
                if (!ProcessExpression(primaryType, outError))
                {
                    return false;
                }
                return ExpectAndConsume({ TokenType::Syntax }, {")"}, outError);
            }

            if (Peek({ TokenType::Syntax }, {"-"}))
            {
                m_Lexer.ConsumeToken();
                auto negNode = m_Shader.AddNode<ast::BinaryExpressionNode>(ast::OperatorType::Subtract);
                m_Shader.PushScope(negNode);
                if (!ProcessExpression(primaryType, outError))
                {
                    m_Shader.PopScope();
                    return false;
                }
                m_Shader.PopScope();
                return true;
            }

            Token nextToken;
            if (!ExpectedGetAndConsume(
                { TokenType::NumericLiteral, TokenType::Identifier, TokenType::StringLiteral, TokenType::Builtin },
                {}, nextToken, outError))
            {
                return false;
            }

            if (nextToken.type == TokenType::Identifier)
            {
                if (Peek({ TokenType::Syntax }, {"("}))
                {
                    return ProcessFunctionCall(nextToken, primaryType, outError);
                }

                auto varInfo = m_Shader.FindVariable(nextToken.value);
                if (!varInfo.has_value())
                {
                    outError = { nextToken.line, nextToken.pos, std::format("Undefined variable {}", nextToken.value) };
                    return false;
                }

                primaryType = varInfo.value().type;
                bool isPropertyAccess = false;
                int arrayIndex = -1;
                std::string arrayIndexVar;

                if (Peek({ TokenType::Syntax }, {"["}))
                {
                    m_Lexer.ConsumeToken(); // '['
                    Token sizeArg;
                    if (!ExpectedGetAndConsume({ TokenType::Identifier, TokenType::NumericLiteral }, {}, sizeArg, outError))
                    {
                        return false;
                    }
                    if (sizeArg.type == TokenType::NumericLiteral) arrayIndex = std::stoi(sizeArg.value);
                    else arrayIndexVar = sizeArg.value;

                    if (!ExpectAndConsume({ TokenType::Syntax }, {"]"}, outError))
                    {
                        return false;
                    }

                    if (varInfo.value().arraySizeConstant == 0 && varInfo->arraySizeVariable.empty())
                    {
                        if (primaryType == ast::AstType::Vec2 || primaryType == ast::AstType::Vec3 || primaryType == ast::AstType::Vec4)
                            primaryType = ast::AstType::Float;
                        else if (ast::TypeUtil::IsIntegerType(primaryType))
                            primaryType = ast::AstType::Int;
                        else if (primaryType == ast::AstType::Mat3)
                            primaryType = ast::AstType::Vec3;
                        else if (primaryType == ast::AstType::Mat4)
                            primaryType = ast::AstType::Vec4;
                    }
                }

                if (Peek({ TokenType::Syntax }, {"."}))
                {
                    ast::AstType propType;
                    if (!ProcessPropertyAccess(primaryType, propType, outError))
                    {
                        return false;
                    }
                    isPropertyAccess = true;
                    primaryType = propType;
                }

                m_Shader.AddNode<ast::VariableReferenceNode>(nextToken.value, m_Shader, arrayIndex, arrayIndexVar);
                if (isPropertyAccess)
                {
                    m_Shader.PopScope();
                }
                return true;
            }
            else if (nextToken.type == TokenType::NumericLiteral)
            {
                if (!ProcessNumericLiteral(nextToken, outError))
                {
                    return false;
                }
                primaryType = IsInteger(nextToken.value) ? ast::AstType::Int : ast::AstType::Float;
                return true;
            }
            else if (nextToken.type == TokenType::StringLiteral)
            {
                return ProcessStringLiteral(nextToken, outError);
            }
            else if (nextToken.type == TokenType::Builtin)
            {
                if (!ProcessBuiltin(nextToken, primaryType, outError))
                {
                    return false;
                }

                if (Peek({ TokenType::Syntax }, {"."}))
                {
                    ast::AstType propType;
                    if (!ProcessPropertyAccess(primaryType, propType, outError))
                    {
                        return false;
                    }
                    primaryType = propType;

                    auto currentParentNode = (m_Shader.GetScopeStack().end() - 2)->m_Node;
                    auto propertyAccess = currentParentNode->m_Children.back();
                    auto builtinIt = currentParentNode->m_Children.end() - 2;
                    auto builtin = *builtinIt;
                    currentParentNode->m_Children.erase(builtinIt);
                    propertyAccess->m_Children.push_back(builtin);

                    m_Shader.PopScope();
                }
                return true;
            }

            outError = { nextToken.line, nextToken.pos, std::format("Unexpected token {}", nextToken.value) };
            return false;
        };

        std::function<bool(ast::AstType&, int)> parseBinary = [&](ast::AstType& lhsType, int minPrecedence) -> bool
        {
            if (!parsePrimary(lhsType))
            {
                return false;
            }

            while (true)
            {
                Token opToken;
                if (!Peek({ TokenType::Syntax }, ast::OperatorUtil::GetOperatorStrings(), opToken))
                {
                    break;
                }

                auto opType = ast::OperatorUtil::StringToOperatorType(opToken.value);
                int prec = GetOperatorPrecedence(opType);
                if (prec < minPrecedence)
                {
                    break;
                }

                m_Lexer.ConsumeToken(); // consume operator

                auto parentScope = m_Shader.GetScopeStack().back().m_Node;
                auto lhsNode = parentScope->TakeLastChild();
                if (!lhsNode)
                {
                    outError = {
                        opToken.line, opToken.pos,
                        std::format("Parser error: missing left-hand side before operator '{}'", opToken.value)
                    };
                    return false;
                }

                auto binNode = m_Shader.AddNode<ast::BinaryExpressionNode>(opType);
                binNode->m_Children.push_back(lhsNode);

                m_Shader.PushScope(binNode);
                ast::AstType rhsType;
                // Left-associative: pass prec + 1 for next operator
                if (!parseBinary(rhsType, prec + 1))
                {
                    m_Shader.PopScope();
                    return false;
                }
                m_Shader.PopScope();

                // Update result type
                if (opType == ast::OperatorType::Less ||
                    opType == ast::OperatorType::LessEquals ||
                    opType == ast::OperatorType::Greater ||
                    opType == ast::OperatorType::GreaterEquals ||
                    opType == ast::OperatorType::Compare ||
                    opType == ast::OperatorType::And ||
                    opType == ast::OperatorType::Or)
                {
                    lhsType = ast::AstType::Bool;
                }
                else if (opType == ast::OperatorType::Multiply ||
                         opType == ast::OperatorType::Divide ||
                         opType == ast::OperatorType::Add ||
                         opType == ast::OperatorType::Subtract)
                {
                    const bool lhsIsScalar = (lhsType == ast::AstType::Float || lhsType == ast::AstType::Int);
                    const bool rhsIsVec = (rhsType == ast::AstType::Vec2 || rhsType == ast::AstType::Vec3 || rhsType == ast::AstType::Vec4 ||
                                           rhsType == ast::AstType::IVec2 || rhsType == ast::AstType::IVec3 || rhsType == ast::AstType::IVec4);
                    if (lhsIsScalar && rhsIsVec)
                        lhsType = rhsType;
                    else if (lhsType == ast::AstType::Mat3 && rhsType == ast::AstType::Vec3)
                        lhsType = ast::AstType::Vec3;
                    else if (lhsType == ast::AstType::Mat4 && rhsType == ast::AstType::Vec4)
                        lhsType = ast::AstType::Vec4;
                }
            }

            return true;
        };

        return parseBinary(outType, 0);
    }

    bool Parser::ProcessForLoop(ParseError& outError)
    {
        auto forLoop = m_Shader.AddNode<ast::ForLoopNode>();
        m_Shader.PushScope(forLoop);

        if (!ExpectAndConsume({TokenType::Syntax}, {"("}, outError))
        {
            return false;
        }

        Token itToken;
        if (!ExpectedGetAndConsume({TokenType::Builtin}, {}, itToken, outError))
        {
            return false;
        }

        auto itType = ast::TypeUtil::GlslToType(itToken.value);
        if (itType == ast::AstType::Invalid)
        {
            outError = { itToken.line, itToken.pos, std::format("Unexpected token {}", itToken.value) };
            return false;
        }

        if (!ProcessVariableDeclaration(itToken, false, outError))
        {
            return false;
        }

        if (!ExpectAndConsume({TokenType::Syntax}, {";"}, outError))
        {
            return false;
        }

        forLoop->m_DeclarationEnded = true;

        ast::AstType expression1Type;
        if (!ProcessExpression(expression1Type, outError))
        {
            return false;
        }

        if (!ExpectAndConsume({TokenType::Syntax}, {";"}, outError))
        {
            return false;
        }

        ast::AstType expression2Type;
        if (!ProcessExpression(expression2Type, outError))
        {
            return false;
        }

        if (!ExpectAndConsume({TokenType::Syntax}, {")"}, outError))
        {
            return false;
        }

        forLoop->m_ExpressionEnded = true;

        if (!ExpectAndConsume({TokenType::Syntax}, {"{"}, outError))
        {
            return false;
        }

        return true;
    }

    bool Parser::ProcessIfStatement(ParseError& outError)
    {
        auto ifNode = m_Shader.AddNode<ast::IfNode>();
        m_Shader.PushScope(ifNode);

        if (!ExpectAndConsume({TokenType::Syntax}, {"("}, outError))
        {
            return false;
        }

        ast::AstType expressionType;
        if (!ProcessExpression(expressionType, outError))
        {
            return false;
        }

        if (expressionType != ast::AstType::Bool)
        {
            outError = { .line = 0, .pos = 0, .error = "If statement expression returning non bool type not supported."};
            return false;
        }

        if (!ExpectAndConsume({TokenType::Syntax}, {")"}, outError))
        {
            return false;
        }

        if (!ExpectAndConsume({TokenType::Syntax}, {"{"}, outError))
        {
            return false;
        }

        return true;
    }

    bool Parser::ProcessElseStatement(ParseError& outError)
    {
        auto ifNode = m_Shader.AddNode<ast::ElseNode>();
        m_Shader.PushScope(ifNode);

        if (!ExpectAndConsume({TokenType::Syntax}, {"{"}, outError))
        {
            return false;
        }

        return true;
    }

    bool Parser::ProcessTextureRead(const Token& token, bool compare, ParseError& outError)
    {
        if (!ExpectAndConsume({TokenType::Syntax}, {"("}, outError))
        {
            return false;
        }

        Token textureVariableToken;
        if (!ExpectedGetAndConsume({TokenType::Identifier}, {}, textureVariableToken, outError))
        {
            return false;
        }

        auto texVarInfo = m_Shader.FindVariable(textureVariableToken.value);
        if (!texVarInfo.has_value())
        {
            outError = {
                textureVariableToken.line, textureVariableToken.pos,
                std::format("Undefined variable: {}", textureVariableToken.value)
            };
            return false;
        }
        const bool cubeCompare = token.value == "textureCompareCube";
        const ast::AstType expectedSamplerType = compare
            ? (cubeCompare ? ast::AstType::SamplerCubeDepth : ast::AstType::Sampler2DDepth)
            : ast::AstType::Sampler2D;
        if (texVarInfo.value().type != expectedSamplerType)
        {
            outError = {
                textureVariableToken.line, textureVariableToken.pos,
                std::format("Unexpected type: {} Expected: {}", ast::TypeUtil::TypeToGlsl(texVarInfo.value().type), cubeCompare ? "samplerCubeDepth (use textureCompareCube)" : compare ? "sampler2DDepth (use textureCompare)" : "sampler2D (use texture)")
            };
            return false;
        }

        int arrayIndex = -1;
        std::string arrayIndexVar;
        if (Peek({TokenType::Syntax}, {"["}))
        {
            m_Lexer.ConsumeToken(); // '['
            Token sizeArg;
            if (!ExpectedGetAndConsume({TokenType::Identifier, TokenType::NumericLiteral}, {}, sizeArg, outError))
            {
                return false;
            }
            if (sizeArg.type == TokenType::NumericLiteral)
            {
                arrayIndex = std::stoi(sizeArg.value);
            }
            else
            {
                arrayIndexVar = sizeArg.value;
            }

            if (!ExpectAndConsume({TokenType::Syntax}, {"]"}, outError))
            {
                return false;
            }
        }

        if (!ExpectAndConsume({TokenType::Syntax}, {","}, outError))
        {
            return false;
        }

        Token uvVariableToken;
        if (!ExpectedGetAndConsume({TokenType::Identifier}, {}, uvVariableToken, outError))
        {
            return false;
        }

        auto uvVarInfo = m_Shader.FindVariable(uvVariableToken.value);
        if (!uvVarInfo.has_value())
        {
            outError = {
                textureVariableToken.line, textureVariableToken.pos,
                std::format("Undefined variable: {}", uvVariableToken.value)
            };
            return false;
        }
        const ast::AstType coordinateType = cubeCompare ? ast::AstType::Vec3 : ast::AstType::Vec2;
        if (uvVarInfo.value().type != coordinateType)
        {
            outError = {
                textureVariableToken.line, textureVariableToken.pos,
                std::format("Unexpected type: {} Expected: {}", ast::TypeUtil::TypeToGlsl(uvVarInfo.value().type), cubeCompare ? "vec3" : "vec2")
            };
            return false;
        }

        std::string compareVarName;
        if (compare)
        {
            if (!ExpectAndConsume({TokenType::Syntax}, {","}, outError))
            {
                return false;
            }

            Token compareVariableToken;
            if (!ExpectedGetAndConsume({TokenType::Identifier}, {}, compareVariableToken, outError))
            {
                return false;
            }

            auto compareVarInfo = m_Shader.FindVariable(compareVariableToken.value);
            if (!compareVarInfo.has_value())
            {
                outError = {
                    compareVariableToken.line, compareVariableToken.pos,
                    std::format("Undefined variable: {}", compareVariableToken.value)
                };
                return false;
            }
            if (compareVarInfo.value().type != ast::AstType::Float)
            {
                outError = {
                    compareVariableToken.line, compareVariableToken.pos,
                    std::format("Unexpected type: {} Expected: float", ast::TypeUtil::TypeToGlsl(compareVarInfo.value().type))
                };
                return false;
            }
            compareVarName = compareVariableToken.value;
        }

        if (!ExpectAndConsume({TokenType::Syntax}, {")"}, outError))
        {
            return false;
        }

        m_Shader.AddNode<ast::TextureSampleNode>(textureVariableToken.value, uvVariableToken.value, arrayIndex, arrayIndexVar, compareVarName, cubeCompare);
        return true;
    }

    bool Parser::ProcessPropertyAccess(const ast::AstType baseType, ast::AstType& returnType, ParseError& outError)
    {
        if (!ExpectAndConsume({TokenType::Syntax}, {"."}, outError))
        {
            return false;
        }

        Token propertyNameToken;
        if (!ExpectedGetAndConsume({TokenType::Identifier}, {}, propertyNameToken, outError))
        {
            return false;
        }

        if (propertyNameToken.value == "x" ||
            propertyNameToken.value == "y" ||
            propertyNameToken.value == "z" ||
            propertyNameToken.value == "w" ||
            propertyNameToken.value == "r" ||
            propertyNameToken.value == "g" ||
            propertyNameToken.value == "b" ||
            propertyNameToken.value == "a")
        {
            returnType = ast::AstType::Float;
        }
        else if (propertyNameToken.value == "xy" ||
                 propertyNameToken.value == "xz" ||
                 propertyNameToken.value == "yx" ||
                 propertyNameToken.value == "zx" ||
                 propertyNameToken.value == "yz" ||
                 propertyNameToken.value == "zy")
        {
            returnType = ast::AstType::Vec2;
        }
        else if (propertyNameToken.value == "xyz" ||
                 propertyNameToken.value == "rgb")
        {
            returnType = ast::AstType::Vec3;
        }
        else
        {
            outError = {
                propertyNameToken.line, propertyNameToken.pos,
                std::format("Unhandled property access {}", propertyNameToken.value)
            };
            return false;
        }

        if (baseType == ast::AstType::IVec2 || baseType == ast::AstType::IVec3 || baseType == ast::AstType::IVec4)
        {
            if (returnType == ast::AstType::Float)
                returnType = ast::AstType::Int;
            else if (returnType == ast::AstType::Vec2)
                returnType = ast::AstType::IVec2;
            else if (returnType == ast::AstType::Vec3)
                returnType = ast::AstType::IVec3;
        }

        auto propertyAccessNode = m_Shader.AddNode<ast::PropertyAccessNode>(propertyNameToken.value);
        m_Shader.PushScope(propertyAccessNode);
        return true;
    }

    bool Parser::ProcessReturnStatement(ParseError& outError)
    {
        auto returnNode = m_Shader.AddNode<ast::ReturnNode>();
        m_Shader.PushScope(returnNode);

        if (!Peek({TokenType::Syntax}, {";"}))
        {
            ast::AstType exprType;
            if (!ProcessExpression(exprType, outError))
            {
                return false;
            }
        }

        m_Shader.PopScope();
        return true;
    }

    bool Parser::ProcessFunctionCall(const Token& nameToken, ast::AstType& outReturnType, ParseError& outError)
    {
        auto sig = m_Shader.FindFunction(nameToken.value);
        if (!sig.has_value())
        {
            outError = {nameToken.line, nameToken.pos, std::format("Undefined function {}", nameToken.value)};
            return false;
        }

        if (!ExpectAndConsume({TokenType::Syntax}, {"("}, outError))
        {
            return false;
        }

        auto callNode = m_Shader.AddNode<ast::FunctionCallNode>(nameToken.value);
        m_Shader.PushScope(callNode);

        size_t argIndex = 0;
        while (!Peek({TokenType::Syntax}, {")"}))
        {
            ast::AstType argType;
            if (!ProcessExpression(argType, outError))
            {
                return false;
            }

            if (argIndex >= sig->params.size())
            {
                outError = {nameToken.line, nameToken.pos, std::format("Too many arguments for function {}", nameToken.value)};
                return false;
            }

            argIndex++;

            if (!Peek({TokenType::Syntax}, {")"}))
            {
                if (!ExpectAndConsume({TokenType::Syntax}, {","}, outError))
                {
                    return false;
                }
            }
        }

        if (!ExpectAndConsume({TokenType::Syntax}, {")"}, outError))
        {
            return false;
        }

        if (argIndex != sig->params.size())
        {
            outError = {nameToken.line, nameToken.pos, std::format("Incorrect number of arguments for function {}", nameToken.value)};
            return false;
        }

        m_Shader.PopScope();
        outReturnType = sig->returnType;
        return true;
    }
}
