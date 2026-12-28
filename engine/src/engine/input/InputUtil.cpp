#include "InputUtil.h"
#include "InputComponent.h"

#if SPARK_EDITOR
#include "engine/Application.h"
#include "editor/util/ViewportUtil.h"
#endif

namespace se::input
{
    void InputUtil::ProcessMouseEvents([[maybe_unused]] const ecs::Id& entity,
                                       InputComponent* input,
                                       const std::function<bool(const MouseEvent&)>& func)
    {
#if SPARK_EDITOR
        auto editor = Application::Get()->GetEditor();
        if (entity != ecs::InvalidEntity && *entity.scene != editor->GetEditorScene() &&
            !editor::util::PosWithinViewport(input->mouseX, input->mouseY))
        {
            return;
        }
#endif
        if (!input->mouseEvents.empty())
        {
            for (int i = static_cast<int>(input->mouseEvents.size()) - 1; i >= 0; --i)
            {
                SPARK_ASSERT(!input->mouseEvents.empty());
                const auto& event = input->mouseEvents[i];
                if (func(event))
                {
                    ConsumeMouseEvent(input, i);
                }
            }
        }
    }

    void InputUtil::ProcessKeyEvents([[maybe_unused]] const ecs::Id& entity,
                                     InputComponent* input,
                                     const std::function<bool(const KeyEvent&)>& func)
    {
#if SPARK_EDITOR
        auto editor = Application::Get()->GetEditor();
        if (entity != ecs::InvalidEntity &&
            *entity.scene != editor->GetEditorScene() &&
            !editor::util::PosWithinViewport(input->mouseX, input->mouseY))
        {
            return;
        }
#endif

        if (!input->keyEvents.empty())
        {
            for (int i = static_cast<int>(input->keyEvents.size()) - 1; i >= 0; --i)
            {
                const auto& event = input->keyEvents[i];
                if (func(event))
                {
                    ConsumeKeyEvent(input, i);
                }
            }
        }
    }

    bool InputUtil::IsKeyDown(const InputComponent* input,
        Key key)
    {
        return input->keyStates[static_cast<int>(key)] == KeyState::Down;
    }

    bool InputUtil::IsAnyModifierKeyDown(const InputComponent* input)
    {
        return IsKeyDown(input, Key::LeftControl) ||
               IsKeyDown(input, Key::RightControl) ||
               IsKeyDown(input, Key::LeftAlt) ||
               IsKeyDown(input, Key::RightAlt) ||
               IsKeyDown(input, Key::LeftSuper) ||
               IsKeyDown(input, Key::RightSuper) ||
               IsKeyDown(input, Key::LeftShift) ||
               IsKeyDown(input, Key::RightShift);
    }

    bool InputUtil::IsCtrlDown(const InputComponent* input)
    {
        return IsKeyDown(input, Key::LeftControl) || IsKeyDown(input, Key::RightControl);
    }

    bool InputUtil::IsAltDown(const InputComponent* input)
    {
        return IsKeyDown(input, Key::LeftAlt) || IsKeyDown(input, Key::RightAlt);
    }

    bool InputUtil::IsShiftDown(const InputComponent* input)
    {
        return IsKeyDown(input, Key::LeftShift) || IsKeyDown(input, Key::RightShift);
    }

    bool InputUtil::IsSuperDown(const InputComponent* input)
    {
        return IsKeyDown(input, Key::LeftSuper) || IsKeyDown(input, Key::RightSuper);
    }

    bool InputUtil::IsMouseButtonDown(const InputComponent* input, MouseButton button)
    {
        return input->mouseButtonStates[static_cast<int>(button)] == KeyState::Down;
    }

    char InputUtil::GetCharForKey(const Key key, const InputComponent* inputComp)
    {
        const bool shiftPressed = inputComp->keyStates[static_cast<int>(Key::LeftShift)] == KeyState::Down ||
            inputComp->keyStates[static_cast<int>(Key::RightShift)] == KeyState::Down;
        switch (key)
        {
            case Key::Unknown:
                return 0;
            case Key::Space:
                return ' ';
            case Key::Apostrophe:
                return shiftPressed ? '"' : '\'';
            case Key::Comma:
                return shiftPressed ? '<' : ',';
            case Key::Minus:
                return shiftPressed ? '_' : '-';
            case Key::Period:
                return shiftPressed ? '>' : '.';
            case Key::ForwardSlash:
                return shiftPressed ? '?' : '/';
            case Key::Key0:
                return shiftPressed ? ')' : '0';
            case Key::Key1:
                return shiftPressed ? '!' : '1';
            case Key::Key2:
                return shiftPressed ? '@' : '2';
            case Key::Key3:
                return shiftPressed ? '#' : '3';
            case Key::Key4:
                return shiftPressed ? '$' : '4';
            case Key::Key5:
                return shiftPressed ? '%' : '5';
            case Key::Key6:
                return shiftPressed ? '^' : '6';
            case Key::Key7:
                return shiftPressed ? '&' : '7';
            case Key::Key8:
                return shiftPressed ? '*' : '8';
            case Key::Key9:
                return shiftPressed ? '(' : '9';
            case Key::Semicolon:
                return shiftPressed ? ':' : ';';
            case Key::Equal:
                return shiftPressed ? '+' : '=';
            case Key::A:
                return shiftPressed ? 'A' : 'a';
            case Key::B:
                return shiftPressed ? 'B' : 'b';
            case Key::C:
                return shiftPressed ? 'C' : 'c';
            case Key::D:
                return shiftPressed ? 'D' : 'd';
            case Key::E:
                return shiftPressed ? 'E' : 'e';
            case Key::F:
                return shiftPressed ? 'F' : 'f';
            case Key::G:
                return shiftPressed ? 'G' : 'g';
            case Key::H:
                return shiftPressed ? 'H' : 'h';
            case Key::I:
                return shiftPressed ? 'I' : 'i';
            case Key::J:
                return shiftPressed ? 'J' : 'j';
            case Key::K:
                return shiftPressed ? 'K' : 'k';
            case Key::L:
                return shiftPressed ? 'L' : 'l';
            case Key::M:
                return shiftPressed ? 'M' : 'm';
            case Key::N:
                return shiftPressed ? 'N' : 'n';
            case Key::O:
                return shiftPressed ? 'O' : 'o';
            case Key::P:
                return shiftPressed ? 'P' : 'p';
            case Key::Q:
                return shiftPressed ? 'Q' : 'q';
            case Key::R:
                return shiftPressed ? 'R' : 'r';
            case Key::S:
                return shiftPressed ? 'S' : 's';
            case Key::T:
                return shiftPressed ? 'T' : 't';
            case Key::U:
                return shiftPressed ? 'U' : 'u';
            case Key::V:
                return shiftPressed ? 'V' : 'v';
            case Key::W:
                return shiftPressed ? 'W' : 'w';
            case Key::X:
                return shiftPressed ? 'X' : 'x';
            case Key::Y:
                return shiftPressed ? 'Y' : 'y';
            case Key::Z:
                return shiftPressed ? 'Z' : 'z';
            case Key::LeftBracket:
                return shiftPressed ? '{' : '[';
            case Key::Backslash:
                return shiftPressed ? '|' : '\\';
            case Key::RightBracket:
                return shiftPressed ? '}' : ']';
            case Key::GraveAccent:
                return shiftPressed ? '~' : '`';
            case Key::Num0:
                return shiftPressed ? 0 : '0';
            case Key::Num1:
                return shiftPressed ? 0 : '1';
            case Key::Num2:
                return shiftPressed ? 0 : '2';
            case Key::Num3:
                return shiftPressed ? 0 : '3';
            case Key::Num4:
                return shiftPressed ? 0 : '4';
            case Key::Num5:
                return shiftPressed ? 0 : '5';
            case Key::Num6:
                return shiftPressed ? 0 : '6';
            case Key::Num7:
                return shiftPressed ? 0 : '7';
            case Key::Num8:
                return shiftPressed ? 0 : '8';
            case Key::Num9:
                return shiftPressed ? 0 : '9';
            case Key::NumDecimal:
            case Key::NumDivide:
            case Key::NumMultiply:
            case Key::NumSubtract:
            case Key::NumAdd:
            case Key::NumEnter:
            case Key::NumEqual:
            case Key::World2:
            case Key::Escape:
            case Key::Enter:
            case Key::Tab:
            case Key::Backspace:
            case Key::Insert:
            case Key::Delete:
            case Key::Right:
            case Key::Left:
            case Key::Down:
            case Key::Up:
            case Key::PageUp:
            case Key::PageDown:
            case Key::Home:
            case Key::End:
            case Key::CapsLock:
            case Key::ScrollLock:
            case Key::NumLock:
            case Key::PrintScreen:
            case Key::Pause:
            case Key::F1:
            case Key::F2:
            case Key::F3:
            case Key::F4:
            case Key::F5:
            case Key::F6:
            case Key::F7:
            case Key::F8:
            case Key::F9:
            case Key::F10:
            case Key::F11:
            case Key::F12:
            case Key::F13:
            case Key::F14:
            case Key::F15:
            case Key::F16:
            case Key::F17:
            case Key::F18:
            case Key::F19:
            case Key::F20:
            case Key::F21:
            case Key::F22:
            case Key::F23:
            case Key::F24:
            case Key::LeftShift:
            case Key::LeftControl:
            case Key::LeftAlt:
            case Key::LeftSuper:
            case Key::RightShift:
            case Key::RightControl:
            case Key::RightAlt:
            case Key::RightSuper:
            case Key::Menu:
                return 0;
            default:
                SPARK_ASSERT(false, "Unhandled key");
                return 0;
        }
    }

    void InputUtil::ConsumeKeyEvent(InputComponent* input,
                                    int index)
    {
        input->keyEvents.erase(std::next(input->keyEvents.begin(), index));
    }

    void InputUtil::ConsumeMouseEvent(InputComponent* input,
                                      int index)
    {
        input->mouseEvents.erase(std::next(input->mouseEvents.begin(), index));
    }
}
