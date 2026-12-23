#pragma once

#include "engine/reflect/Reflect.h"

namespace se::math
{
    struct IntVec4
    {
        SPARK_POD_CLASS()

        IntVec4() : x(0), y(0), z(0), w(0)
        {
        }

        IntVec4(int _x, int _y, int _z, int _w) : x(_x), y(_y), z(_z), w(_w)
        {
        }

        SPARK_MEMBER(Serialized)
        int x;

        SPARK_MEMBER(Serialized)
        int y;

        SPARK_MEMBER(Serialized)
        int z;

        SPARK_MEMBER(Serialized)
        int w;

        bool operator==(const IntVec4&) const = default;
    };
}
