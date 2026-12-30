#pragma once

#include "spark.h"
#include "engine/asset/shader/Shader.h"
#include "engine/math/math.h"
#include "engine/reflect/Reflect.h"

namespace se::asset::shader::graph
{
    SPARK_ENUM()
    enum class ShaderGraphNodeKind
    {
        Entry,
        Output,
        Constant,
        Uniform,
        TextureSample,
        Operator,
        Function,
        Split,
        Combine,
        Setting,
        TextureCompare,
        FunctionEntry,
        Assign,
        If,
        For,
        Return,
        Scope,
        Evaluate,
        Variable,
        Member,
        Index,
        Call,
        Reroute
    };

    struct ShaderGraphNode : reflect::ObjectBase
    {
        SPARK_CLASS()

        SPARK_MEMBER(Serialized)
        int id = 0;

        SPARK_MEMBER(Serialized)
        ShaderGraphNodeKind kind = ShaderGraphNodeKind::Constant;

        SPARK_MEMBER(Serialized)
        math::Vec2 position = {};

        SPARK_MEMBER(Serialized)
        std::string name = {};

        SPARK_MEMBER(Serialized)
        math::Vec4 value = {};

        SPARK_MEMBER(Serialized)
        std::vector<std::string> ports = {};

        SPARK_MEMBER(Serialized)
        std::vector<std::string> types = {};

        SPARK_MEMBER(Serialized)
        std::string function = {};

        SPARK_MEMBER(Serialized)
        int parent = 0;

        SPARK_MEMBER(Serialized)
        std::string section = {};

        SPARK_MEMBER(Serialized)
        float width = 0.f;

        SPARK_MEMBER(Serialized)
        float height = 0.f;

        SPARK_MEMBER(Serialized)
        float elseHeight = 0.f;
    };

    struct ShaderGraphConstant : reflect::ObjectBase
    {
        SPARK_CLASS()

        SPARK_MEMBER(Serialized)
        std::string type = {};

        SPARK_MEMBER(Serialized)
        std::string name = {};

        SPARK_MEMBER(Serialized)
        std::string value = {};
    };

    struct ShaderGraphDeclaration : reflect::ObjectBase
    {
        SPARK_CLASS()

        SPARK_MEMBER(Serialized)
        std::string type = {};

        SPARK_MEMBER(Serialized)
        std::string name = {};

        SPARK_MEMBER(Serialized)
        std::string flags = {};

        SPARK_MEMBER(Serialized)
        std::string size = {};
    };

    struct ShaderGraphLocal : reflect::ObjectBase
    {
        SPARK_CLASS()

        SPARK_MEMBER(Serialized)
        int id = 0;

        SPARK_MEMBER(Serialized)
        std::string type = {};

        SPARK_MEMBER(Serialized)
        std::string name = {};

        SPARK_MEMBER(Serialized)
        std::string value = {};

        SPARK_MEMBER(Serialized)
        std::string function = {};

        SPARK_MEMBER(Serialized)
        int parent = 0;

        SPARK_MEMBER(Serialized)
        std::string section = {};
    };

    struct ShaderGraphLink : reflect::ObjectBase
    {
        SPARK_CLASS()

        SPARK_MEMBER(Serialized)
        int fromNode = 0;

        SPARK_MEMBER(Serialized)
        std::string fromPin = {};

        SPARK_MEMBER(Serialized)
        int toNode = 0;

        SPARK_MEMBER(Serialized)
        std::string toPin = {};
    };

    struct ShaderGraph : reflect::ObjectBase
    {
        SPARK_CLASS()

        SPARK_MEMBER(Serialized)
        ShaderType stage = ShaderType::Fragment;

        SPARK_MEMBER(Serialized)
        std::vector<ShaderGraphNode> nodes = {};

        SPARK_MEMBER(Serialized)
        std::vector<ShaderGraphLink> links = {};

        SPARK_MEMBER(Serialized)
        std::vector<ShaderGraphConstant> constants = {};

        SPARK_MEMBER(Serialized)
        std::vector<ShaderGraphLocal> locals = {};

        SPARK_MEMBER(Serialized)
        std::vector<ShaderGraphDeclaration> uniforms = {};

        SPARK_MEMBER(Serialized)
        std::vector<ShaderGraphDeclaration> settings = {};
    };
}
