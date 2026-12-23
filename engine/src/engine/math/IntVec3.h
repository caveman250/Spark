#pragma once

#include "engine/reflect/Reflect.h"

namespace se::math
{
    struct IntVec3
    {
        SPARK_POD_CLASS()

        IntVec3() : x(0), y(0), z(0)
        {
        }

        IntVec3(int _x, int _y, int _z) : x(_x), y(_y), z(_z)
        {
        }

        SPARK_MEMBER(Serialized)
        int x;

        SPARK_MEMBER(Serialized)
        int y;

        SPARK_MEMBER(Serialized)
        int z;

        bool operator==(const IntVec3&) const = default;
    };
}
