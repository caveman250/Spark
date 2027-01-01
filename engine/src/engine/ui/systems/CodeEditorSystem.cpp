#include "CodeEditorSystem.h"

#include "UIKeyboardInputSystem.h"
#include "UIMouseInputSystem.h"
#include "engine/input/InputComponent.h"
#include "engine/input/InputUtil.h"
#include "engine/profiling/Profiler.h"
#include "engine/ui/components/CodeEditorComponent.h"
#include "engine/ui/components/KeyInputComponent.h"
#include "engine/ui/components/MouseInputComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/util/CodeEditorLayout.h"
#include "engine/ui/util/CodeEditorUtil.h"
#include "platform/Clipboard.h"
#include "platform/MouseCursorUtil.h"

namespace se::ui::systems
{
    using components::CodeEditKind;
    using components::CodeEditorComponent;
    using components::CodePosition;

    static constexpr float DoubleClickTime = 0.4f;

    static CodePosition PositionAtMouse(const CodeEditorComponent& editor,
                                        const util::CodeEditorMetrics& metrics,
                                        const Rect& rect,
                                        const input::InputComponent& input)
    {
        const float x = static_cast<float>(input.mouseX - rect.topLeft.x) - metrics.gutterWidth + editor.scroll.x;
        const float y = static_cast<float>(input.mouseY - rect.topLeft.y) + editor.scroll.y;
        return {
            static_cast<int>(std::floor(y / metrics.lineHeight)),
            static_cast<int>(std::floor(x / metrics.advance + 0.5f))
        };
    }

    static void HandleKey(CodeEditorComponent& editor,
                          const input::Key key,
                          const input::InputComponent& input,
                          const int pageLines)
    {
        const bool shift = input::InputUtil::IsShiftDown(&input);
        const bool alt = input::InputUtil::IsAltDown(&input);
        const bool super = input::InputUtil::IsSuperDown(&input);
        const bool ctrl = input::InputUtil::IsCtrlDown(&input);
        const bool command = super || ctrl;
        const int lastLine = static_cast<int>(editor.lines.size()) - 1;

        if (command)
        {
            switch (key)
            {
                case input::Key::S:
                    editor.onSaveRequested.Broadcast();
                    return;
                case input::Key::A:
                    util::SelectAllCode(editor);
                    return;
                case input::Key::C:
                case input::Key::X:
                    if (util::HasCodeSelection(editor))
                    {
                        Clipboard::SetText(util::GetCodeSelection(editor));
                        if (key == input::Key::X && !editor.readOnly)
                        {
                            util::EraseCode(editor, false, false);
                        }
                    }
                    return;
                case input::Key::V:
                    if (const auto text = Clipboard::GetText(); !text.empty() && !editor.readOnly)
                    {
                        util::InsertCodeText(editor, text, CodeEditKind::Other);
                    }
                    return;
                case input::Key::Z:
                    if (!editor.readOnly)
                    {
                        shift ? util::RedoCodeEdit(editor) : util::UndoCodeEdit(editor);
                    }
                    return;
                case input::Key::Y:
                    if (!editor.readOnly)
                    {
                        util::RedoCodeEdit(editor);
                    }
                    return;
                default:
                    break;
            }
        }

        switch (key)
        {
            case input::Key::Left:
                super ? util::MoveCodeCaretToLineStart(editor, shift)
                      : util::MoveCodeCaretHorizontal(editor, -1, alt || ctrl, shift);
                return;
            case input::Key::Right:
                super ? util::SetCodeCaret(editor, { editor.caret.line, std::numeric_limits<int>::max() }, shift)
                      : util::MoveCodeCaretHorizontal(editor, 1, alt || ctrl, shift);
                return;
            case input::Key::Up:
                super ? util::SetCodeCaret(editor, {}, shift) : util::MoveCodeCaretVertical(editor, -1, shift);
                return;
            case input::Key::Down:
                super ? util::SetCodeCaret(editor, { lastLine, std::numeric_limits<int>::max() }, shift)
                      : util::MoveCodeCaretVertical(editor, 1, shift);
                return;
            case input::Key::PageUp:
                util::MoveCodeCaretVertical(editor, -pageLines, shift);
                return;
            case input::Key::PageDown:
                util::MoveCodeCaretVertical(editor, pageLines, shift);
                return;
            case input::Key::Home:
                util::MoveCodeCaretToLineStart(editor, shift);
                return;
            case input::Key::End:
                util::SetCodeCaret(editor, { editor.caret.line, std::numeric_limits<int>::max() }, shift);
                return;
            case input::Key::Escape:
                editor.focused = false;
                editor.meshDirty = true;
                return;
            default:
                break;
        }

        if (editor.readOnly)
        {
            return;
        }

        switch (key)
        {
            case input::Key::Backspace:
                util::EraseCode(editor, false, alt || ctrl);
                return;
            case input::Key::Delete:
                util::EraseCode(editor, true, alt || ctrl);
                return;
            case input::Key::Enter:
            case input::Key::NumEnter:
                util::InsertCodeNewLine(editor);
                return;
            case input::Key::Tab:
                util::IndentCode(editor, shift);
                return;
            default:
                break;
        }

        if (command)
        {
            return;
        }

        if (const char c = input::InputUtil::GetCharForKey(key, &input))
        {
            util::InsertCodeText(editor, std::string(1, c), CodeEditKind::Type);
        }
    }

    ecs::SystemDeclaration CodeEditorSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("Code Editor System")
                    .WithComponent<components::CodeEditorComponent>()
                    .WithComponent<const components::RectTransformComponent>()
                    .WithComponent<const components::WidgetComponent>()
                    .WithComponent<const components::MouseInputComponent>()
                    .WithComponent<components::KeyInputComponent>()
                    .WithSingletonComponent<const input::InputComponent>()
                    .WithDependency<UIMouseInputSystem>()
                    .WithDependency<UIKeyboardInputSystem>();
    }

    void CodeEditorSystem::OnUpdate(const ecs::QueryResults& results)
    {
        SPARK_PROFILE_BEGIN_BLOCK("CodeEditorSystem::OnUpdate");

        const float dt = Application::Get()->GetDeltaTime();
        ecs::ForEachArcheType(results, ecs::UpdateMode::SingleThreaded, false, [dt](const ecs::SystemUpdateData& updateData)
        {
            const auto& entities = updateData.GetEntities();
            auto* editors = updateData.GetComponentArray<components::CodeEditorComponent>();
            const auto* transforms = updateData.GetComponentArray<const components::RectTransformComponent>();
            const auto* widgets = updateData.GetComponentArray<const components::WidgetComponent>();
            const auto* mouseComps = updateData.GetComponentArray<const components::MouseInputComponent>();
            auto* keyComps = updateData.GetComponentArray<components::KeyInputComponent>();
            const auto* input = updateData.GetSingletonComponent<const input::InputComponent>();

            for (size_t i = 0; i < entities.size(); ++i)
            {
                auto& editor = editors[i];
                const auto& rect = transforms[i].rect;
                const auto& widget = widgets[i];
                const auto& mouse = mouseComps[i];
                auto& keys = keyComps[i];

                const bool visible = widget.visibility == Visibility::Visible && widget.parentVisibility == Visibility::Visible;
                const auto metrics = util::GetCodeEditorMetrics(editor);
                if (!visible || !metrics)
                {
                    editor.focused = false;
                    keys.keyMask = input::Key::Unknown;
                    continue;
                }

                editor.time += dt;
                const bool mouseDown = input::InputUtil::IsMouseButtonDown(input, input::MouseButton::Left);

                if (mouseDown && !editor.mouseWasDown && !mouse.hovered && editor.focused)
                {
                    editor.focused = false;
                    editor.meshDirty = true;
                }
                editor.mouseWasDown = mouseDown;

                for (const auto& event : mouse.mouseEvents)
                {
                    if (event.scrollDelta != 0 || event.horizontalScrollDelta != 0.f)
                    {
                        editor.scroll.x += event.horizontalScrollDelta;
                        editor.scroll.y += static_cast<float>(event.scrollDelta);
                        editor.meshDirty = true;
                    }
                    else if (event.button == input::MouseButton::Left && event.state == input::KeyState::Down)
                    {
                        const auto position = PositionAtMouse(editor, *metrics, rect, *input);
                        const auto previous = editor.caret;
                        util::SetCodeCaret(editor, position, input::InputUtil::IsShiftDown(input));
                        if (editor.time - editor.lastClickTime < DoubleClickTime && previous == editor.caret)
                        {
                            util::SelectCodeWord(editor);
                        }
                        else
                        {
                            editor.dragging = true;
                        }
                        editor.lastClickTime = editor.time;
                        editor.focused = true;
                    }
                }

                if (editor.dragging)
                {
                    if (mouseDown)
                    {
                        const auto position = PositionAtMouse(editor, *metrics, rect, *input);
                        if (position != editor.caret)
                        {
                            util::SetCodeCaret(editor, position, true);
                        }
                    }
                    else
                    {
                        editor.dragging = false;
                    }
                }

                if (mouse.hovered)
                {
                    MouseCursorUtil::SetMouseCursor(MouseCursor::IBeam);
                }
                else if (mouse.lastHovered)
                {
                    MouseCursorUtil::SetMouseCursor(MouseCursor::Arrow);
                }

                if (editor.focused)
                {
                    const int pageLines = std::max(1, static_cast<int>(rect.size.y / metrics->lineHeight) - 1);
                    for (auto it = keys.keyEvents.rbegin(); it != keys.keyEvents.rend(); ++it)
                    {
                        if (it->state == input::KeyState::Down)
                        {
                            HandleKey(editor, it->key, *input, pageLines);
                        }
                    }

                    const bool wasOn = std::fmod(editor.blinkTime, 1.f) < 0.5f;
                    editor.blinkTime += dt;
                    if (wasOn != (std::fmod(editor.blinkTime, 1.f) < 0.5f))
                    {
                        editor.meshDirty = true;
                    }
                }
                keys.keyMask = editor.focused ? static_cast<input::Key>(0xFFFFFFFF) : input::Key::Unknown;

                util::ClampCodeScroll(editor, *metrics, rect);
            }
        });
    }
}
