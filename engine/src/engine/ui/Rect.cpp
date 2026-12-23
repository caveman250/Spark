#include "Rect.h"

namespace se::ui
{
    bool Rect::Contains(const math::IntVec2 &point) const
    {
        return point.x >= topLeft.x && point.y >= topLeft.y &&
                point.x <= topLeft.x + size.x && point.y <= topLeft.y + size.y;
    }

    bool Rect::Contains(const Rect& bb) const
    {
       return Contains(bb.topLeft) && Contains(bb.topLeft + bb.size);
    }

    bool Rect::Overlaps(const Rect &bb) const
    {
        math::IntVec2 bottomRight = topLeft + size;
        math::IntVec2 otherBottomRight = bb.topLeft + bb.size;

        return bb.topLeft.x <= bottomRight.x && otherBottomRight.x >= topLeft.x &&
                bb.topLeft.y <= bottomRight.y && otherBottomRight.y >= topLeft.y;
    }

    bool Rect::Intersects(const Rect& bb) const
    {
        return size.x > 0 && size.y > 0 && bb.size.x > 0 && bb.size.y > 0 &&
               static_cast<int64_t>(topLeft.x) < static_cast<int64_t>(bb.topLeft.x) + bb.size.x &&
               static_cast<int64_t>(bb.topLeft.x) < static_cast<int64_t>(topLeft.x) + size.x &&
               static_cast<int64_t>(topLeft.y) < static_cast<int64_t>(bb.topLeft.y) + bb.size.y &&
               static_cast<int64_t>(bb.topLeft.y) < static_cast<int64_t>(topLeft.y) + size.y;
    }
}