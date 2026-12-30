#pragma once

#include "platform/MouseCursorUtil.h"
#include "CodeEditorComponent.h"
#include "engine/asset/AssetReference.h"
#include "engine/asset/font/Font.h"
#include "engine/ecs/Component.h"
#include "engine/math/math.h"
#include "engine/ui/Rect.h"

namespace se::ui::components
{
    struct NodeGraphField
    {
        std::string label = {};
        std::string value = {};
        bool editable = false;
    };

    struct NodeGraphNode
    {
        int id = 0;
        std::string title = {};
        math::Vec4 colour = {};
        math::Vec2 position = {};
        std::vector<std::string> inputs = {};
        std::vector<std::string> outputs = {};
        std::vector<NodeGraphField> fields = {};
        bool deletable = true;
        std::vector<std::string> outputLabels = {};
        bool reroute = false;
        int parent = 0;
        std::string section = {};
        std::vector<std::string> sectionPins = {};
        std::vector<std::string> sectionLabels = {};
        std::vector<std::string> startOutputs = {};
        float width = 0.f;
        std::vector<float> sectionHeights = {};
        bool error = false;
    };

    struct NodeGraphLink
    {
        int fromNode = 0;
        std::string fromPin = {};
        int toNode = 0;
        std::string toPin = {};
    };

    enum class NodeGraphEventKind
    {
        Changed,
        ContextRequested,
        FieldPressed,
        FieldCommitted,
        Save,
        Undo,
        Redo,
        LinkSplitRequested
    };

    struct NodeGraphEvent
    {
        NodeGraphEventKind kind = NodeGraphEventKind::Changed;
        int node = -1;
        int field = -1;
        std::string text = {};
        math::Vec2 position = {};
        NodeGraphLink link = {};
        int parent = 0;
        std::string section = {};
    };

    struct NodeGraphDropTarget
    {
        int node = 0;
        std::string section = {};
        math::Vec2 min = {};
        math::Vec2 max = {};
        int depth = 0;
    };

    enum class NodeGraphDrag
    {
        None,
        Pan,
        Node,
        Link,
        Resize
    };

    struct NodeGraphComponent : ecs::Component
    {
        SPARK_COMPONENT()

        asset::AssetReference<asset::Font> font = {};
        int fontSize = 13;

        std::vector<NodeGraphNode> nodes = {};
        std::vector<NodeGraphLink> links = {};
        std::vector<NodeGraphEvent> events = {};

        math::Vec2 pan = {};
        float zoom = 1.f;
        int selected = -1;
        bool focused = false;
        bool mouseWasDown = false;

        NodeGraphDrag drag = NodeGraphDrag::None;
        math::Vec2 dragOffset = {};
        math::Vec2 mouse = {};
        bool dragMoved = false;
        std::vector<NodeGraphDropTarget> dropTargets = {};
        bool resizeWidth = false;
        int resizeSection = -1;
        math::Vec2 resizeStart = {};
        math::Vec2 resizeSize = {};
        float resizeNextHeight = 0.f;
        MouseCursor cursor = MouseCursor::Arrow;
        std::map<int, math::Vec2> resizePositions = {};
        std::map<int, math::Vec2> resizeSizes = {};
        int linkNode = -1;
        std::string linkPin = {};
        bool linkFromOutput = true;

        NodeGraphLink clickedLink = {};
        double clickedLinkTime = 0.0;

        int pressedNode = -1;
        int pressedField = -1;

        int editNode = -1;
        int editField = -1;
        std::string editText = {};

        bool meshDirty = true;
        Rect lastRect = {};
        std::vector<CodeDrawLayer> layers = {};
    };
}
