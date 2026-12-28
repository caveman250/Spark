#pragma once

#include "engine/ui/components/CodeEditorComponent.h"

namespace se::ui::util
{
    constexpr int CodeTabSize = 4;

    std::string SanitiseCodeText(const std::string& text);
    void SetCodeText(components::CodeEditorComponent& editor, const std::string& text);
    std::string GetCodeText(const components::CodeEditorComponent& editor);

    bool HasCodeSelection(const components::CodeEditorComponent& editor);
    std::string GetCodeSelection(const components::CodeEditorComponent& editor);

    void InsertCodeText(components::CodeEditorComponent& editor, const std::string& text, components::CodeEditKind kind);
    void InsertCodeNewLine(components::CodeEditorComponent& editor);
    void EraseCode(components::CodeEditorComponent& editor, bool forwards, bool wholeWord);
    void IndentCode(components::CodeEditorComponent& editor, bool outdent);

    void UndoCodeEdit(components::CodeEditorComponent& editor);
    void RedoCodeEdit(components::CodeEditorComponent& editor);

    void SetCodeCaret(components::CodeEditorComponent& editor, components::CodePosition position, bool select);
    void MoveCodeCaretHorizontal(components::CodeEditorComponent& editor, int direction, bool wholeWord, bool select);
    void MoveCodeCaretVertical(components::CodeEditorComponent& editor, int lineDelta, bool select);
    void MoveCodeCaretToLineStart(components::CodeEditorComponent& editor, bool select);
    void SelectAllCode(components::CodeEditorComponent& editor);
    void SelectCodeWord(components::CodeEditorComponent& editor);
}
