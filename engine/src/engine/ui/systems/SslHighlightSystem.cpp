#include "SslHighlightSystem.h"

#include "CodeEditorSystem.h"
#include "engine/profiling/Profiler.h"
#include "engine/ui/components/CodeEditorComponent.h"
#include "engine/ui/components/SslHighlightComponent.h"
#include "engine/ui/util/SslHighlightUtil.h"

namespace se::ui::systems
{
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

                util::ApplySslHighlight(editor, highlight);
                highlight.highlightedRevision = editor.textRevision;
            }
        });
    }
}
