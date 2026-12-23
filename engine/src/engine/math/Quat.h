#pragma once

#include "engine/reflect/Reflect.h"
#include "Mat4.h"
#include "Vec3.h"

namespace se::math
{
    struct Quat
    {
        SPARK_POD_CLASS()

        Quat() : x(0.f), y(0.f), z(0.f), w(1.f)
        {
        }

        Quat(float _x, float _y, float _z, float _w) : x(_x), y(_y), z(_z), w(_w)
        {
        }

        SPARK_MEMBER(Serialized)
        float x;

        SPARK_MEMBER(Serialized)
        float y;

        SPARK_MEMBER(Serialized)
        float z;

        SPARK_MEMBER(Serialized)
        float w;
    };

    Quat Normalise(const Quat& quat);
    Quat Conjugate(const Quat& quat);
    Quat Multiply(const Quat& lhs, const Quat& rhs);
    Quat Nlerp(const Quat& from, const Quat& to, float alpha);
    Mat4 ComposeTransform(const Vec3& position, const Quat& rotation, const Vec3& scale);
    void DecomposeTransform(const Mat4& transform, Vec3& position, Quat& rotation, Vec3& scale);
}
