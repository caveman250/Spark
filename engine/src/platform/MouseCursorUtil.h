#pragma once

#include "engine/reflect/Reflect_fwd.h"

namespace se
{
    SPARK_ENUM()
    enum class MouseCursor
    {
        Arrow,
        IBeam,
        ResizeLeftRight,
        ResizeUpDown,
        ResizeTopLeftBottomRight,
        ResizeTopRightBottomLeft
    };

    class MouseCursorUtil
    {
    public:
        static void InitCursors();
        static void SetMouseCursor(MouseCursor cursor);
        static void FreeCursors();
    };
}