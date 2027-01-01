#pragma once

#include "engine/asset/AssetReference.h"
#include "engine/asset/font/Font.h"
#include "engine/ecs/Component.h"
#include "engine/ecs/Signal.h"
#include "engine/math/math.h"
#include "engine/render/IndexBuffer.h"
#include "engine/render/MaterialInstance.h"
#include "engine/render/VertexBuffer.h"
#include "engine/ui/Rect.h"

namespace se::ui::components
{
    struct CodePosition
    {
        int line = 0;
        int column = 0;

        auto operator<=>(const CodePosition&) const = default;
    };

    struct CodeSnapshot
    {
        std::vector<std::string> lines = {};
        CodePosition caret = {};
        CodePosition anchor = {};
    };

    enum class CodeEditKind
    {
        None,
        Type,
        Erase,
        Other
    };

    struct CodeDrawLayer
    {
        math::Vec4 colour = {};
        bool isText = false;
        std::shared_ptr<render::MaterialInstance> material = nullptr;
        int materialPixelSize = 0;
        render::VertexBufferHandle vertBuffer = {};
        render::IndexBufferHandle indexBuffer = {};
        bool visible = false;
    };

    struct CodeEditorComponent : ecs::Component
    {
        SPARK_COMPONENT()

        asset::AssetReference<asset::Font> font = {};
        int fontSize = 14;
        bool readOnly = false;

        std::vector<std::string> lines = { "" };
        CodePosition caret = {};
        CodePosition anchor = {};
        int preferredColumn = 0;

        std::vector<CodeSnapshot> undoStack = {};
        std::vector<CodeSnapshot> redoStack = {};
        CodeEditKind lastEdit = CodeEditKind::None;

        uint32_t textRevision = 1;

        std::vector<std::vector<uint8_t>> colours = {};
        std::vector<math::Vec3> palette = { { 0.85f, 0.85f, 0.85f } };

        math::Vec2 scroll = {};
        bool focused = false;
        bool dragging = false;
        bool mouseWasDown = false;
        bool scrollToCaret = false;
        float blinkTime = 0.f;
        float lastClickTime = -1.f;
        float time = 0.f;

        ecs::Signal<> onSaveRequested = {};

        bool meshDirty = true;
        Rect lastRect = {};
        std::vector<CodeDrawLayer> layers = {};
    };
}
