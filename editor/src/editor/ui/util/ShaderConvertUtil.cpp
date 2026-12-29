#include "ShaderConvertUtil.h"

#include "editor/Editor.h"
#include "engine/Application.h"
#include "engine/asset/AssetManager.h"
#include "engine/asset/builder/AssetBuilder.h"
#include "engine/asset/shader/GraphShader.h"
#include "engine/asset/shader/graph/ShaderGraphCompiler.h"
#include "engine/asset/shader/graph/ShaderGraphImporter.h"
#include "engine/asset/shader/graph/ShaderGraphNodes.h"
#include "engine/asset/util/AssetUtil.h"
#include "engine/io/VFS.h"
#include "engine/render/Material.h"
#include "engine/render/Renderer.h"

namespace se::editor::ui::util
{
    namespace graph = asset::shader::graph;

    static std::vector<asset::AssetReference<asset::Shader>> Reload(const std::vector<asset::AssetReference<asset::Shader>>& shaders)
    {
        std::vector<asset::AssetReference<asset::Shader>> ret = {};
        for (const auto& shader : shaders)
        {
            ret.emplace_back(shader.GetAssetPath());
        }
        return ret;
    }

    bool ConvertShader(const std::string& path, std::string& outError)
    {
        auto* editor = Application::Get()->GetEditor();
        if (editor->GetModeManager().IsEditingAsset())
        {
            outError = "Close the asset editor before converting";
            return false;
        }

        auto* assetManager = asset::AssetManager::Get();
        auto& vfs = io::VFS::Get();
        const auto shader = assetManager->GetAsset<asset::Shader>(path);
        if (!shader)
        {
            outError = "The shader could not be loaded";
            return false;
        }

        const bool isGraph = shader->GetReflectType() == asset::GraphShader::GetReflection();
        const std::string extension = isGraph ? ".sgraph" : ".ssl";
        const std::string sourcePath = shader->m_SourcePath.empty() ? asset::util::GetSourcePath(path, extension) : shader->m_SourcePath;
        const std::string newSourcePath = sourcePath.substr(0, sourcePath.find_last_of('.')) + (isGraph ? ".ssl" : ".sgraph");
        if (!vfs.Exists(sourcePath))
        {
            outError = "Missing source file " + sourcePath;
            return false;
        }
        if (vfs.Exists(newSourcePath))
        {
            outError = newSourcePath + " already exists";
            return false;
        }

        const std::string source = vfs.ReadText(sourcePath).c_str();
        std::string converted = {};
        if (isGraph)
        {
            const auto shaderGraph = graph::ParseShaderGraph(source);
            if (!shaderGraph)
            {
                outError = "The graph could not be read";
                return false;
            }
            const auto text = graph::GenerateShaderGraphSource(*shaderGraph, outError);
            if (!text || !graph::CompileShaderGraph(*shaderGraph, outError))
            {
                return false;
            }
            converted = *text;
        }
        else
        {
            const auto shaderGraph = graph::ImportShaderSource(source, outError);
            if (!shaderGraph || !graph::CompileShaderGraph(*shaderGraph, outError))
            {
                return false;
            }
            converted = graph::SerialiseShaderGraph(*shaderGraph);
        }

        render::Renderer::Get<render::Renderer>()->WaitForIdle();
        vfs.WriteText(newSourcePath, converted);
        asset::builder::AssetBuilder::ProcessAsset(newSourcePath, path);
        vfs.Delete(sourcePath);

        assetManager->ReleaseAsset(path);
        for (const auto& material : assetManager->GetCachedMaterialsUsing(path))
        {
            material->SetShaders(Reload(material->GetVertShaders()), Reload(material->GetFragShaders()));
            material->PushState();
        }
        editor->GetThumbnailCache().Invalidate(path);
        return true;
    }
}
