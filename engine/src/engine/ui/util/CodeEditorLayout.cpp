#include "CodeEditorLayout.h"

#include "engine/Application.h"
#include "engine/asset/builder/FontBlueprint.h"
#include "platform/IWindow.h"

namespace se::ui::util
{
    std::optional<CodeEditorMetrics> GetCodeEditorMetrics(const components::CodeEditorComponent& editor)
    {
        if (!editor.font.IsSet())
        {
            return std::nullopt;
        }

        const auto* window = Application::Get()->GetWindow();
        const auto font = editor.font.GetAsset();

        CodeEditorMetrics metrics = {};
        metrics.pixelSize = static_cast<int>(editor.fontSize * window->GetContentScale());
        metrics.scale = metrics.pixelSize <= asset::builder::FontBlueprint::BitmapCutoffSize
            ? window->GetContentScale()
            : static_cast<float>(metrics.pixelSize) / asset::builder::FontBlueprint::Scale;
        metrics.advance = font->GetCharData(' ', metrics.pixelSize).advanceWidth * metrics.scale;
        metrics.lineHeight = std::ceil(font->GetLineHeight(metrics.pixelSize));
        const auto digits = std::max<size_t>(3, std::to_string(editor.lines.size()).size());
        metrics.gutterWidth = std::round(metrics.advance * static_cast<float>(digits + 2));
        return metrics;
    }

    void ClampCodeScroll(components::CodeEditorComponent& editor, const CodeEditorMetrics& metrics, const Rect& rect)
    {
        const auto previous = editor.scroll;
        const float width = std::max(0.f, static_cast<float>(rect.size.x) - metrics.gutterWidth);
        const float height = static_cast<float>(rect.size.y);

        if (editor.scrollToCaret && height > 0.f)
        {
            const float caretX = static_cast<float>(editor.caret.column) * metrics.advance;
            const float caretY = static_cast<float>(editor.caret.line) * metrics.lineHeight;
            editor.scroll.x = std::clamp(editor.scroll.x, std::max(0.f, caretX + metrics.advance - width), caretX);
            editor.scroll.y = std::clamp(editor.scroll.y, std::max(0.f, caretY + metrics.lineHeight - height), std::max(caretY, 0.f));
            editor.scrollToCaret = false;
        }

        size_t longestLine = 0;
        for (const auto& line : editor.lines)
        {
            longestLine = std::max(longestLine, line.size());
        }
        const float maxX = std::max(0.f, static_cast<float>(longestLine + 2) * metrics.advance - width);
        const float maxY = std::max(0.f, static_cast<float>(editor.lines.size()) * metrics.lineHeight + metrics.lineHeight - height);
        editor.scroll.x = std::clamp(editor.scroll.x, 0.f, maxX);
        editor.scroll.y = std::clamp(editor.scroll.y, 0.f, maxY);

        if (previous != editor.scroll)
        {
            editor.meshDirty = true;
        }
    }
}
