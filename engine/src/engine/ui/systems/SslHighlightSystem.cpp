#include "SslHighlightSystem.h"

#include "CodeEditorSystem.h"
#include "engine/asset/shader/compiler/Builtins.h"
#include "engine/profiling/Profiler.h"
#include "engine/ui/components/CodeEditorComponent.h"
#include "engine/ui/components/SslHighlightComponent.h"

namespace se::ui::systems
{
    enum class SslColour : uint8_t
    {
        Text,
        Keyword,
        Type,
        Function,
        Number,
        Directive
    };

    static SslColour ClassifyWord(const std::string& word, const bool isCall)
    {
        static const std::unordered_set<std::string> types = {
            "int", "float", "double", "half", "void", "vec2", "vec3", "vec4", "ivec2", "ivec3", "ivec4",
            "mat3", "mat4", "sampler2D", "sampler2DDepth", "samplerCubeDepth"
        };
        static const std::unordered_set<std::string> keywords = {
            "layout", "in", "out", "port", "uniform", "setting", "for", "if", "else", "internal", "shared",
            "return", "const"
        };

        if (types.contains(word))
        {
            return SslColour::Type;
        }
        if (keywords.contains(word))
        {
            return SslColour::Keyword;
        }
        if (word == "SSL_VERTEX" || word == "SSL_FRAGMENT")
        {
            return SslColour::Directive;
        }
        if (isCall || asset::shader::compiler::Builtins::IsBuiltin(word))
        {
            return SslColour::Function;
        }
        return SslColour::Text;
    }

    static std::vector<uint8_t> HighlightLine(const std::string& line)
    {
        std::vector<uint8_t> colours(line.size(), static_cast<uint8_t>(SslColour::Text));
        const auto isWordChar = [](const char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; };

        size_t i = 0;
        while (i < line.size())
        {
            if (!isWordChar(line[i]))
            {
                ++i;
                continue;
            }

            size_t end = i;
            const bool isNumber = std::isdigit(static_cast<unsigned char>(line[i]));
            while (end < line.size() && (isWordChar(line[end]) || (isNumber && line[end] == '.')))
            {
                ++end;
            }

            const auto next = line.find_first_not_of(' ', end);
            const bool isCall = next != std::string::npos && line[next] == '(';
            const auto colour = isNumber ? SslColour::Number : ClassifyWord(line.substr(i, end - i), isCall);
            std::fill(colours.begin() + i, colours.begin() + end, static_cast<uint8_t>(colour));
            i = end;
        }
        return colours;
    }

    ecs::SystemDeclaration SslHighlightSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("SSL Highlight System")
                    .WithComponent<components::CodeEditorComponent>()
                    .WithComponent<components::SslHighlightComponent>()
                    .WithDependency<CodeEditorSystem>();
    }

    void SslHighlightSystem::OnUpdate(const ecs::QueryResults& results)
    {
        SPARK_PROFILE_BEGIN_BLOCK("SslHighlightSystem::OnUpdate");

        ecs::ForEachArcheType(results, ecs::UpdateMode::SingleThreaded, false, [](const ecs::SystemUpdateData& updateData)
        {
            auto* editors = updateData.GetComponentArray<components::CodeEditorComponent>();
            auto* highlights = updateData.GetComponentArray<components::SslHighlightComponent>();

            for (size_t i = 0; i < updateData.GetEntities().size(); ++i)
            {
                auto& editor = editors[i];
                auto& highlight = highlights[i];
                if (highlight.highlightedRevision == editor.textRevision)
                {
                    continue;
                }

                editor.palette = {
                    highlight.textColour,
                    highlight.keywordColour,
                    highlight.typeColour,
                    highlight.functionColour,
                    highlight.numberColour,
                    highlight.directiveColour
                };
                editor.colours.clear();
                for (const auto& line : editor.lines)
                {
                    editor.colours.push_back(HighlightLine(line));
                }
                editor.meshDirty = true;
                highlight.highlightedRevision = editor.textRevision;
            }
        });
    }
}
