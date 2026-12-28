#include "GraphShaderBlueprint.h"

#if SPARK_EDITOR

#include "engine/asset/shader/GraphShader.h"
#include "engine/asset/shader/graph/ShaderGraphCompiler.h"
#include "engine/asset/shader/graph/ShaderGraphNodes.h"
#include "engine/io/VFS.h"
#include "engine/reflect/Util.h"

namespace se::asset::builder
{
    std::regex GraphShaderBlueprint::GetFilePattern() const
    {
        return std::regex(".*\\.sgraph");
    }

    std::vector<BuiltAsset> GraphShaderBlueprint::BuildAsset(const std::string& path, const std::string&) const
    {
        const auto graph = shader::graph::ParseShaderGraph(io::VFS::Get().ReadText(path));
        if (!graph)
        {
            debug::Log::Error("Failed to read shader graph {}", path);
            return {};
        }

        std::string error = {};
        const auto compiled = shader::graph::CompileShaderGraph(*graph, error);
        if (!compiled)
        {
            debug::Log::Error("Failed to compile shader graph {}: {}", path, error);
            return {};
        }

        GraphShader asset = {};
        static_cast<Shader&>(asset) = *compiled;
        asset.m_Graph = *graph;
        asset.m_SourcePath = path;
        return { { reflect::SerialiseType<GraphShader>(&asset), "" } };
    }
}

#endif
