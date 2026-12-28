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
        Matrix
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
    };
}
