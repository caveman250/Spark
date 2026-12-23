#pragma once
#include "engine/math/math.h"
#include "engine/reflect/Reflect.h"

namespace se::ui
{
    class Rect 
    {
        SPARK_POD_CLASS()

        SPARK_MEMBER(Serialized)
        math::IntVec2 topLeft;

        SPARK_MEMBER(Serialized)
        math::IntVec2 size;

        bool operator==(const Rect& rhs) const
        {
            return topLeft == rhs.topLeft && size == rhs.size;
        }

        bool Contains(const math::IntVec2& point) const;
        bool Contains(const Rect& bb) const;
        bool Overlaps(const Rect& bb) const;
        // Unlike Overlaps, empty rects and rects that only share an edge do not intersect.
        bool Intersects(const Rect& bb) const;
    };
}
