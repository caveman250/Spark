#pragma once

#include "Shader.h"
#include "engine/asset/shader/graph/ShaderGraph.h"

namespace se::asset
{
    class GraphShader : public Shader
    {
        SPARK_CLASS()

    public:
        std::string GetSourceFileExtension() const override { return ".sgraph"; }

        SPARK_MEMBER(Serialized)
        shader::graph::ShaderGraph m_Graph = {};
    };
}
