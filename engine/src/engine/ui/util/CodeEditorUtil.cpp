#include "CodeEditorUtil.h"

namespace se::ui::util
{
    using components::CodeEditKind;
    using components::CodeEditorComponent;
    using components::CodePosition;
    using components::CodeSnapshot;

    static constexpr size_t MaxUndoSteps = 200;

    static bool IsWordChar(const char c)
    {
        return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
    }

    std::string SanitiseCodeText(const std::string& text)
    {
        std::string result = {};
        result.reserve(text.size());
        for (const char c : text)
        {
            if (c == '\t')
            {
                result.append(CodeTabSize, ' ');
            }
            else if (c == '\n' || (c >= 32 && c < 127))
            {
                result += c;
            }
            else if (c != '\r')
            {
                result += '?';
            }
        }
        return result;
    }

    static int LineLength(const CodeEditorComponent& editor, const int line)
    {
        return static_cast<int>(editor.lines[line].size());
    }

    static CodePosition Clamp(const CodeEditorComponent& editor, CodePosition position)
    {
        position.line = std::clamp(position.line, 0, static_cast<int>(editor.lines.size()) - 1);
        position.column = std::clamp(position.column, 0, LineLength(editor, position.line));
        return position;
    }

    static void TextChanged(CodeEditorComponent& editor)
    {
        editor.textRevision++;
        editor.preferredColumn = editor.caret.column;
        editor.scrollToCaret = true;
        editor.meshDirty = true;
        editor.blinkTime = 0.f;
    }

    static void PushUndo(CodeEditorComponent& editor, const CodeEditKind kind)
    {
        if (kind != CodeEditKind::Other && editor.lastEdit == kind && !HasCodeSelection(editor))
        {
            return;
        }

        editor.undoStack.push_back({ editor.lines, editor.caret, editor.anchor });
        if (editor.undoStack.size() > MaxUndoSteps)
        {
            editor.undoStack.erase(editor.undoStack.begin());
        }
        editor.redoStack.clear();
        editor.lastEdit = kind;
    }

    static void EraseRange(CodeEditorComponent& editor, const CodePosition start, const CodePosition end)
    {
        const std::string tail = editor.lines[end.line].substr(end.column);
        editor.lines[start.line].erase(start.column);
        editor.lines[start.line] += tail;
        editor.lines.erase(editor.lines.begin() + start.line + 1, editor.lines.begin() + end.line + 1);
        editor.caret = start;
        editor.anchor = start;
    }

    static void EraseSelection(CodeEditorComponent& editor)
    {
        if (HasCodeSelection(editor))
        {
            EraseRange(editor, std::min(editor.caret, editor.anchor), std::max(editor.caret, editor.anchor));
        }
    }

    static void InsertAtCaret(CodeEditorComponent& editor, const std::string& text)
    {
        const std::string tail = editor.lines[editor.caret.line].substr(editor.caret.column);
        editor.lines[editor.caret.line].erase(editor.caret.column);

        for (const char c : text)
        {
            if (c == '\n')
            {
                editor.caret.line++;
                editor.lines.insert(editor.lines.begin() + editor.caret.line, std::string{});
            }
            else
            {
                editor.lines[editor.caret.line] += c;
            }
        }

        editor.caret.column = LineLength(editor, editor.caret.line);
        editor.lines[editor.caret.line] += tail;
        editor.anchor = editor.caret;
    }

    static CodePosition StepPosition(const CodeEditorComponent& editor, CodePosition position, const int direction, const bool wholeWord)
    {
        if (direction < 0 && position.column == 0)
        {
            if (position.line > 0)
            {
                position.line--;
                position.column = LineLength(editor, position.line);
            }
            return position;
        }
        if (direction > 0 && position.column == LineLength(editor, position.line))
        {
            if (position.line < static_cast<int>(editor.lines.size()) - 1)
            {
                position.line++;
                position.column = 0;
            }
            return position;
        }

        if (!wholeWord)
        {
            position.column += direction;
            return position;
        }

        const auto& line = editor.lines[position.line];
        const auto next = [&line, &position, direction]()
        {
            return line[direction > 0 ? position.column : position.column - 1];
        };
        const auto canStep = [&line, &position, direction]()
        {
            return direction > 0 ? position.column < static_cast<int>(line.size()) : position.column > 0;
        };
        while (canStep() && !IsWordChar(next()))
        {
            position.column += direction;
        }
        while (canStep() && IsWordChar(next()))
        {
            position.column += direction;
        }
        return position;
    }

    void SetCodeText(CodeEditorComponent& editor, const std::string& text)
    {
        editor.lines = { "" };
        editor.caret = {};
        editor.anchor = {};
        InsertAtCaret(editor, SanitiseCodeText(text));
        editor.caret = {};
        editor.anchor = {};
        editor.undoStack.clear();
        editor.redoStack.clear();
        editor.lastEdit = CodeEditKind::None;
        editor.scroll = {};
        TextChanged(editor);
    }

    std::string GetCodeText(const CodeEditorComponent& editor)
    {
        std::string result = {};
        for (size_t i = 0; i < editor.lines.size(); ++i)
        {
            if (i > 0)
            {
                result += '\n';
            }
            result += editor.lines[i];
        }
        return result;
    }

    bool HasCodeSelection(const CodeEditorComponent& editor)
    {
        return editor.caret != editor.anchor;
    }

    std::string GetCodeSelection(const CodeEditorComponent& editor)
    {
        const auto start = std::min(editor.caret, editor.anchor);
        const auto end = std::max(editor.caret, editor.anchor);
        if (start.line == end.line)
        {
            return editor.lines[start.line].substr(start.column, end.column - start.column);
        }

        std::string result = editor.lines[start.line].substr(start.column) + '\n';
        for (int line = start.line + 1; line < end.line; ++line)
        {
            result += editor.lines[line] + '\n';
        }
        return result + editor.lines[end.line].substr(0, end.column);
    }

    void InsertCodeText(CodeEditorComponent& editor, const std::string& text, const CodeEditKind kind)
    {
        PushUndo(editor, kind);
        EraseSelection(editor);
        InsertAtCaret(editor, SanitiseCodeText(text));
        TextChanged(editor);
    }

    void InsertCodeNewLine(CodeEditorComponent& editor)
    {
        const auto start = std::min(editor.caret, editor.anchor);
        const auto& line = editor.lines[start.line];
        const auto firstChar = line.find_first_not_of(' ');
        int indent = std::min(start.column, static_cast<int>(firstChar == std::string::npos ? line.size() : firstChar));
        if (start.column > 0 && line[start.column - 1] == '{')
        {
            indent += CodeTabSize;
        }
        InsertCodeText(editor, '\n' + std::string(indent, ' '), CodeEditKind::Other);
    }

    void EraseCode(CodeEditorComponent& editor, const bool forwards, const bool wholeWord)
    {
        if (!HasCodeSelection(editor))
        {
            const auto other = StepPosition(editor, editor.caret, forwards ? 1 : -1, wholeWord);
            if (other == editor.caret)
            {
                return;
            }
            PushUndo(editor, CodeEditKind::Erase);
            EraseRange(editor, std::min(editor.caret, other), std::max(editor.caret, other));
        }
        else
        {
            PushUndo(editor, CodeEditKind::Other);
            EraseSelection(editor);
        }
        TextChanged(editor);
    }

    void IndentCode(CodeEditorComponent& editor, const bool outdent)
    {
        const auto start = std::min(editor.caret, editor.anchor);
        const auto end = std::max(editor.caret, editor.anchor);
        if (!outdent && start.line == end.line)
        {
            InsertCodeText(editor, std::string(CodeTabSize - start.column % CodeTabSize, ' '), CodeEditKind::Other);
            return;
        }

        PushUndo(editor, CodeEditKind::Other);
        const int lastLine = end.column == 0 && end.line > start.line ? end.line - 1 : end.line;
        for (int i = start.line; i <= lastLine; ++i)
        {
            auto& line = editor.lines[i];
            int change = CodeTabSize;
            if (outdent)
            {
                const auto firstChar = line.find_first_not_of(' ');
                const int spaces = static_cast<int>(firstChar == std::string::npos ? line.size() : firstChar);
                change = -std::min(spaces, CodeTabSize);
                line.erase(0, -change);
            }
            else
            {
                line.insert(0, change, ' ');
            }

            for (auto* position : { &editor.caret, &editor.anchor })
            {
                if (position->line == i)
                {
                    position->column = std::max(0, position->column + change);
                }
            }
        }
        TextChanged(editor);
    }

    static void RestoreSnapshot(CodeEditorComponent& editor, std::vector<CodeSnapshot>& from, std::vector<CodeSnapshot>& to)
    {
        if (from.empty())
        {
            return;
        }

        to.push_back({ editor.lines, editor.caret, editor.anchor });
        editor.lines = std::move(from.back().lines);
        editor.caret = from.back().caret;
        editor.anchor = from.back().anchor;
        from.pop_back();
        editor.lastEdit = CodeEditKind::None;
        TextChanged(editor);
    }

    void UndoCodeEdit(CodeEditorComponent& editor)
    {
        RestoreSnapshot(editor, editor.undoStack, editor.redoStack);
    }

    void RedoCodeEdit(CodeEditorComponent& editor)
    {
        RestoreSnapshot(editor, editor.redoStack, editor.undoStack);
    }

    void SetCodeCaret(CodeEditorComponent& editor, const CodePosition position, const bool select)
    {
        editor.caret = Clamp(editor, position);
        if (!select)
        {
            editor.anchor = editor.caret;
        }
        editor.preferredColumn = editor.caret.column;
        editor.lastEdit = CodeEditKind::None;
        editor.scrollToCaret = true;
        editor.meshDirty = true;
        editor.blinkTime = 0.f;
    }

    void MoveCodeCaretHorizontal(CodeEditorComponent& editor, const int direction, const bool wholeWord, const bool select)
    {
        if (!select && !wholeWord && HasCodeSelection(editor))
        {
            SetCodeCaret(editor, direction < 0 ? std::min(editor.caret, editor.anchor) : std::max(editor.caret, editor.anchor), false);
            return;
        }
        SetCodeCaret(editor, StepPosition(editor, editor.caret, direction, wholeWord), select);
    }

    void MoveCodeCaretVertical(CodeEditorComponent& editor, const int lineDelta, const bool select)
    {
        const int preferredColumn = editor.preferredColumn;
        SetCodeCaret(editor, { editor.caret.line + lineDelta, preferredColumn }, select);
        editor.preferredColumn = preferredColumn;
    }

    void MoveCodeCaretToLineStart(CodeEditorComponent& editor, const bool select)
    {
        const auto firstChar = editor.lines[editor.caret.line].find_first_not_of(' ');
        const int indent = firstChar == std::string::npos ? 0 : static_cast<int>(firstChar);
        SetCodeCaret(editor, { editor.caret.line, editor.caret.column == indent ? 0 : indent }, select);
    }

    void SelectAllCode(CodeEditorComponent& editor)
    {
        const int lastLine = static_cast<int>(editor.lines.size()) - 1;
        SetCodeCaret(editor, {}, false);
        SetCodeCaret(editor, { lastLine, LineLength(editor, lastLine) }, true);
        editor.scrollToCaret = false;
    }

    void SelectCodeWord(CodeEditorComponent& editor)
    {
        const auto& line = editor.lines[editor.caret.line];
        int start = editor.caret.column;
        int end = editor.caret.column;
        while (start > 0 && IsWordChar(line[start - 1]))
        {
            start--;
        }
        while (end < static_cast<int>(line.size()) && IsWordChar(line[end]))
        {
            end++;
        }
        SetCodeCaret(editor, { editor.caret.line, start }, false);
        SetCodeCaret(editor, { editor.caret.line, end }, true);
    }
}
