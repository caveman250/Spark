#include "CodeEditorRenderSystem.h"

#include "CodeEditorSystem.h"
#include "SslHighlightSystem.h"
#include "engine/Application.h"
#include "engine/asset/AssetManager.h"
#include "engine/asset/builder/FontBlueprint.h"
#include "engine/profiling/Profiler.h"
#include "engine/render/Material.h"
#include "engine/render/RenderCommand.h"
#include "engine/render/Renderer.h"
#include "engine/ui/components/CodeEditorComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/singleton_components/UIRenderComponent.h"
#include "engine/ui/util/CodeEditorLayout.h"
#include "engine/ui/util/CodeEditorUtil.h"
#include "engine/ui/util/MeshUtil.h"
#include "platform/IWindow.h"

namespace se::ui::systems
{
    using components::CodeDrawLayer;
    using components::CodeEditorComponent;

    enum RectLayer
    {
        Background,
        CurrentLine,
        Selection,
        Gutter,
        Caret,
        ScrollThumb,
        LineNumbers,
        FirstTextLayer
    };

    static void AddQuad(asset::StaticMesh& mesh, const float left, const float top, const float right, const float bottom)
    {
        const auto offset = static_cast<uint32_t>(mesh.vertices.size());
        mesh.vertices.push_back({ left, bottom, 0 });
        mesh.vertices.push_back({ right, bottom, 0 });
        mesh.vertices.push_back({ right, top, 0 });
        mesh.vertices.push_back({ left, top, 0 });
        mesh.indices.insert(mesh.indices.end(), { offset + 1, offset + 3, offset, offset + 3, offset + 1, offset + 2 });
        mesh.uvs.insert(mesh.uvs.end(), { { 0.f, 0.f }, { 1.f, 0.f }, { 1.f, 1.f }, { 0.f, 1.f } });
    }

    static void BuildMeshes(CodeEditorComponent& editor, const util::CodeEditorMetrics& metrics, const Rect& rect)
    {
        const size_t layerCount = FirstTextLayer + editor.palette.size();
        editor.layers.resize(layerCount);
        std::vector<asset::StaticMesh> meshes(layerCount);

        const auto setColour = [&editor](const size_t layer, const math::Vec4& colour, const bool isText)
        {
            editor.layers[layer].colour = colour;
            editor.layers[layer].isText = isText;
        };
        setColour(Background, { 0.11f, 0.11f, 0.12f, 1.f }, false);
        setColour(CurrentLine, { 0.16f, 0.16f, 0.18f, 1.f }, false);
        setColour(Selection, { 0.15f, 0.31f, 0.47f, 1.f }, false);
        setColour(Gutter, { 0.13f, 0.13f, 0.14f, 1.f }, false);
        setColour(Caret, { 0.9f, 0.9f, 0.9f, 1.f }, false);
        setColour(ScrollThumb, { 0.32f, 0.32f, 0.35f, 1.f }, false);
        setColour(LineNumbers, { 0.45f, 0.47f, 0.5f, 1.f }, true);
        for (size_t i = 0; i < editor.palette.size(); ++i)
        {
            const auto& colour = editor.palette[i];
            setColour(FirstTextLayer + i, { colour.x, colour.y, colour.z, 1.f }, true);
        }

        const auto font = editor.font.GetAsset();
        const float width = static_cast<float>(rect.size.x);
        const float height = static_cast<float>(rect.size.y);
        const float lineHeight = metrics.lineHeight;
        const float ascent = font->GetAscent(metrics.pixelSize);
        const float textLeft = metrics.gutterWidth - std::round(editor.scroll.x);
        const float scrollY = std::round(editor.scroll.y);

        AddQuad(meshes[Background], 0.f, 0.f, width, height);
        AddQuad(meshes[Gutter], 0.f, 0.f, metrics.gutterWidth, height);

        const int lineCount = static_cast<int>(editor.lines.size());
        const int firstLine = std::clamp(static_cast<int>(scrollY / lineHeight), 0, lineCount - 1);
        const int lastLine = std::clamp(static_cast<int>((scrollY + height) / lineHeight), 0, lineCount - 1);
        const auto selectionStart = std::min(editor.caret, editor.anchor);
        const auto selectionEnd = std::max(editor.caret, editor.anchor);
        const auto columnX = [textLeft, &metrics](const int column)
        {
            return textLeft + std::round(static_cast<float>(column) * metrics.advance);
        };

        std::vector<uint32_t> indexOffsets(layerCount, 0);
        const auto addGlyph = [&](const size_t layer, const char c, const float x, const float baseline)
        {
            std::optional<math::Vec2> snap = {};
            util::CreateCharMesh(font->GetCharData(c, metrics.pixelSize),
                                 math::IntVec2(static_cast<int>(std::round(x)), static_cast<int>(std::round(baseline))),
                                 meshes[layer], indexOffsets[layer], metrics.pixelSize, metrics.scale, snap);
        };

        for (int line = firstLine; line <= lastLine; ++line)
        {
            const float top = static_cast<float>(line) * lineHeight - scrollY;
            const float baseline = top + ascent;
            const auto& text = editor.lines[line];
            const int length = static_cast<int>(text.size());

            if (editor.focused && line == editor.caret.line)
            {
                AddQuad(meshes[CurrentLine], metrics.gutterWidth, top, width, top + lineHeight);
            }

            if (util::HasCodeSelection(editor) && line >= selectionStart.line && line <= selectionEnd.line)
            {
                const int start = line == selectionStart.line ? selectionStart.column : 0;
                const int end = line == selectionEnd.line ? selectionEnd.column : length + 1;
                const float left = std::max(columnX(start), metrics.gutterWidth);
                const float right = columnX(end);
                if (right > left)
                {
                    AddQuad(meshes[Selection], left, top, right, top + lineHeight);
                }
            }

            const auto number = std::to_string(line + 1);
            float numberX = metrics.gutterWidth - std::round(static_cast<float>(number.size() + 1) * metrics.advance);
            for (const char c : number)
            {
                addGlyph(LineNumbers, c, numberX, baseline);
                numberX += metrics.advance;
            }

            for (int column = 0; column < length; ++column)
            {
                const float x = columnX(column);
                if (text[column] == ' ' || x < metrics.gutterWidth - 1.f || x > width)
                {
                    continue;
                }

                size_t colour = 0;
                if (line < static_cast<int>(editor.colours.size()) && column < static_cast<int>(editor.colours[line].size()))
                {
                    colour = std::min<size_t>(editor.colours[line][column], editor.palette.size() - 1);
                }
                addGlyph(FirstTextLayer + colour, text[column], x, baseline);
            }

            if (editor.focused && line == editor.caret.line && std::fmod(editor.blinkTime, 1.f) < 0.5f)
            {
                const float x = columnX(editor.caret.column);
                if (x >= metrics.gutterWidth - 1.f)
                {
                    AddQuad(meshes[Caret], x, top, x + std::max(2.f, metrics.scale), top + lineHeight);
                }
            }
        }

        const float contentHeight = static_cast<float>(lineCount + 1) * lineHeight;
        if (contentHeight > height && height > 0.f)
        {
            const float thumbHeight = std::max(20.f, height * height / contentHeight);
            const float thumbTop = (height - thumbHeight) * (editor.scroll.y / (contentHeight - height));
            AddQuad(meshes[ScrollThumb], width - 8.f, thumbTop, width - 2.f, thumbTop + thumbHeight);
        }

        auto* renderer = render::Renderer::Get<render::Renderer>();
        for (size_t i = 0; i < layerCount; ++i)
        {
            auto& layer = editor.layers[i];
            layer.visible = !meshes[i].vertices.empty();
            if (layer.visible)
            {
                layer.vertBuffer = renderer->CreateVertexBuffer(meshes[i]);
                layer.indexBuffer = renderer->CreateIndexBuffer(meshes[i]);
            }
        }
    }

    static void CreateMaterial(CodeDrawLayer& layer, const CodeEditorComponent& editor, const int pixelSize)
    {
        auto* assetManager = asset::AssetManager::Get();
        const char* path = !layer.isText ? "/engine_assets/materials/editor_runtime_flat_color.sass"
            : pixelSize <= asset::builder::FontBlueprint::BitmapCutoffSize ? "/engine_assets/materials/text_bitmap.sass"
            : "/engine_assets/materials/text_sdf.sass";
        layer.material = std::make_shared<render::MaterialInstance>(assetManager->GetAsset<render::Material>(path));
        if (layer.isText)
        {
            auto texture = editor.font.GetAsset()->GetTextureAsset(pixelSize);
            layer.material->SetUniform("Texture", 1, &texture);
        }
    }

    ecs::SystemDeclaration CodeEditorRenderSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("Code Editor Render System")
                    .WithComponent<components::CodeEditorComponent>()
                    .WithComponent<const components::RectTransformComponent>()
                    .WithComponent<const components::WidgetComponent>()
                    .WithSingletonComponent<singleton_components::UIRenderComponent>()
                    .WithDependency<CodeEditorSystem>()
                    .WithDependency<SslHighlightSystem>();
    }

    void CodeEditorRenderSystem::OnRender(const ecs::QueryResults& results)
    {
        SPARK_PROFILE_BEGIN_BLOCK("CodeEditorRenderSystem::OnRender");

        auto* renderer = render::Renderer::Get<render::Renderer>();
        const auto* window = Application::Get()->GetWindow();
        math::Vec2 windowSize = { static_cast<float>(window->GetWidth()), static_cast<float>(window->GetHeight()) };

        ecs::ForEachArcheType(results, ecs::UpdateMode::SingleThreaded, false, [renderer, &windowSize](const ecs::SystemUpdateData& updateData)
        {
            const auto& entities = updateData.GetEntities();
            auto* editors = updateData.GetComponentArray<components::CodeEditorComponent>();
            const auto* transforms = updateData.GetComponentArray<const components::RectTransformComponent>();
            const auto* widgets = updateData.GetComponentArray<const components::WidgetComponent>();
            auto* renderComp = updateData.GetSingletonComponent<singleton_components::UIRenderComponent>();

            for (size_t i = 0; i < entities.size(); ++i)
            {
                const auto& entity = entities[i];
                auto& editor = editors[i];
                const auto& transform = transforms[i];
                const auto& widget = widgets[i];

                const auto metrics = util::GetCodeEditorMetrics(editor);
                if (!metrics || widget.visibility != Visibility::Visible || widget.parentVisibility != Visibility::Visible ||
                    transform.rect.size.x <= 0 || transform.rect.size.y <= 0)
                {
                    continue;
                }

                if (editor.meshDirty || editor.lastRect.size != transform.rect.size)
                {
                    util::ClampCodeScroll(editor, *metrics, transform.rect);
                    BuildMeshes(editor, *metrics, transform.rect);
                    editor.meshDirty = false;
                    editor.lastRect = transform.rect;
                }

                const UILayerKey key(transform.layer, ecs::IsEditorEntity(entity));
                renderComp->mutex.lock();
                renderComp->entityPreRenderCommands[entity].push_back(
                    UIRenderCommand(renderer->AllocRenderCommand<render::commands::PushScissor>(transform.rect), key));

                math::Vec2 pos = transform.rect.topLeft;
                for (auto& layer : editor.layers)
                {
                    if (!layer.visible)
                    {
                        continue;
                    }
                    if (!layer.material)
                    {
                        CreateMaterial(layer, editor, metrics->pixelSize);
                    }

                    layer.material->SetUniform("pos", 1, &pos);
                    layer.material->SetUniform("screenSize", 1, &windowSize);
                    if (layer.isText)
                    {
                        math::Vec3 colour = { layer.colour.x, layer.colour.y, layer.colour.z };
                        layer.material->SetUniform("textColour", 1, &colour);
                    }
                    else
                    {
                        layer.material->SetUniform("uniform_color", 1, &layer.colour);
                    }

                    const auto command = renderer->AllocRenderCommand<render::commands::SubmitUI>(layer.material, layer.vertBuffer, layer.indexBuffer);
                    renderComp->entityRenderCommands[entity].push_back(UIRenderCommand(command, key));
                }

                renderComp->entityPostRenderCommands[entity].push_back(
                    UIRenderCommand(renderer->AllocRenderCommand<render::commands::PopScissor>(), key));
                renderComp->mutex.unlock();
            }
        });
    }
}
