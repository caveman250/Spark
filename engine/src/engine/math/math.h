#pragma once
#include "IntVec2.h"
#include "IntVec3.h"
#include "IntVec4.h"
#include "Mat3.h"
#include "Mat4.h"
#include "Quat.h"
#include "Vec2.h"
#include "Vec3.h"
#include "Vec4.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace se::math
{
    bool FloatEqual(float a, float b);
    float Radians(float degrees);
    float Degrees(float radians);
    float InverseSqrt(float f);
    Mat4 AxisAngle(Vec3 axis, float angle);
    Vec3 EulerFromMat4(const Mat4& mat);
    float DirToYawDegrees(const math::Vec3& direction);
    float SignedDeltaDegrees(const float targetDegrees, const float currentDegrees);
}
