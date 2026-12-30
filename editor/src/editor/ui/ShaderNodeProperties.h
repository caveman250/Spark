#pragma once

#include "PropertiesWindow.h"
#include "engine/asset/shader/graph/ShaderGraph.h"
#include "engine/reflect/Object.h"
#include "engine/reflect/Reflect.h"

#include <deque>

namespace se::editor::ui
{
    SPARK_ENUM()
    enum class ShaderValueType
    {
        Float,
        Int,
        Bool,
        Vec2,
        Vec3,
        Vec4,
        IVec2,
        IVec3,
        IVec4,
        Mat3,
        Mat4,
        Sampler2D,
        Void
    };

    SPARK_ENUM()
    enum class ShaderDepthSamplerType
    {
        Sampler2DDepth,
        SamplerCubeDepth
    };

    struct ShaderParameterProperty : reflect::ObjectBase
    {
        SPARK_CLASS()

        SPARK_MEMBER(Serialized)
        ShaderValueType type = ShaderValueType::Float;

        SPARK_MEMBER(Serialized)
        std::string name = {};
    };

    struct ShaderVariableProperty : reflect::ObjectBase
    {
        SPARK_CLASS()

        SPARK_MEMBER(Serialized)
        std::string name = {};

        std::vector<std::string> options = {};
    };

    struct ShaderNodeValues
    {
        std::vector<std::string> fields = {};
        std::vector<std::pair<std::string, std::string>> parameters = {};
        std::vector<bool> ports = {};

        bool operator==(const ShaderNodeValues&) const = default;
    };

    struct ShaderNodeProperties
    {
        asset::shader::graph::ShaderGraphNodeKind kind = asset::shader::graph::ShaderGraphNodeKind::Constant;
        std::vector<std::string> labels = {};
        std::vector<std::string> portNames = {};
        std::deque<std::string> text = {};
        ShaderVariableProperty variable = {};
        ShaderValueType type = ShaderValueType::Float;
        ShaderDepthSamplerType samplerType = ShaderDepthSamplerType::Sampler2DDepth;
        std::vector<ShaderParameterProperty> parameters = {};
        std::deque<bool> ports = {};
        bool internal = false;
        bool shared = false;
        ShaderNodeValues source = {};
        ShaderNodeValues shown = {};
    };

    using ShaderNodePropertyCache = std::map<int, ShaderNodeProperties>;

    ShaderNodeValues ReadShaderNode(const asset::shader::graph::ShaderGraph& graph, const asset::shader::graph::ShaderGraphNode& node,
                                    ShaderNodeProperties& properties);
    void ShowShaderNode(ShaderNodeProperties& properties, const ShaderNodeValues& values);
    ShaderNodeValues EditedShaderNode(const ShaderNodeProperties& properties);
    PropertyList CreateShaderNodePropertyList(const std::string& title, ShaderNodeProperties& properties);
}
