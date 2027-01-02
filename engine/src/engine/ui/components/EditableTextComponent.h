#pragma once

#include "spark.h"
#include "engine/asset/font/Font.h"
#include "engine/ecs/Signal.h"
#include "engine/render/ResourceHandle.h"
#include "engine/render/MaterialInstance.h"
#include "engine/ui/util/MeshUtil.h"

namespace se::ui::systems
{
    class TextRenderSystem;
}

namespace se::ui::components
{
    struct EditableTextComponent : ecs::Component
    {
        SPARK_WIDGET_COMPONENT()

        // text
        SPARK_MEMBER(Serialized)
        asset::AssetReference<asset::Font> font = { };

        SPARK_MEMBER(Serialized)
        int fontSize = 1;

        SPARK_MEMBER(Serialized)
        std::string text = { };

        SPARK_MEMBER(Serialized)
        math::Vec3 textColour = { 1.f };

        SPARK_MEMBER(Serialized)
        text::Alignment alignment = text::Alignment::Left;

        SPARK_MEMBER(Serialized)
        text::WrapMode wrap = text::WrapMode::Crop;

        // edit mode
        bool enabled = true;
        bool inEditMode = false;
        bool mouseDown = false;
        bool didDoubleClick = false;
        uint64_t lastClickTime = 0;
        bool isDragging = false;
        std::string editText = { };
        int caretPosition = 0;
        int lastCaretPosition = 0;
        ecs::Signal<std::string> onComitted = {};
        ecs::Signal<> onCancelled = {};
        ecs::Signal<int> onCaretMoved = {};
        bool dragToEdit = false;
        bool dragPressed = false;
        bool dragActive = false;
        int dragStartMouseX = 0;
        ecs::Signal<> onDragStarted = {};
        ecs::Signal<float> onDragged = {};
        ecs::Signal<> onDragEnded = {};
        int selectionStart = -1;
        int selectionEnd = -1;
        int lastSelectionStart = -1;
        int lastSelectionEnd = -1;

        // internal
        std::shared_ptr<render::MaterialInstance> materialInstance = { };
        std::shared_ptr<render::MaterialInstance> selectionMaterialInstance = { };
        render::VertexBufferHandle vertBuffer = { };
        render::IndexBufferHandle indexBuffer = { };
        render::VertexBufferHandle selectionVertBuffer = {};
        render::IndexBufferHandle selectionIndexBuffer = {};
        int lastFontSize = { };
        std::string lastText = { };
        float renderOffset = 0.f;
    };
}

#include "engine/ui/DesiredSizeCalculator.h"

namespace se::ui
{
    template<>
    inline math::IntVec2 DesiredSizeCalculator::GetDesiredSize<components::EditableTextComponent>(ecs::System*,
                                                                                                  [[maybe_unused]] const ecs::Id& entity,
                                                                                                  components::RectTransformComponent& thisRect,
                                                                                                  const components::EditableTextComponent* text)
    {
        const auto window = Application::Get()->GetWindow();
        const auto ret = util::MeasureText(&thisRect.rect,
            text->font.GetAsset().get(),
            static_cast<int>(text->fontSize * window->GetContentScale()),
            &text->text,
            true,
            text->wrap);
        return ret;
    }
}
