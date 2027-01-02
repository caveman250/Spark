#include "Quat.h"
#include "math.h"

namespace se::math
{
    Quat Normalise(const Quat& quat)
    {
        const float length = std::sqrt(quat.x * quat.x + quat.y * quat.y + quat.z * quat.z + quat.w * quat.w);
        if (length <= 0.f)
        {
            return {};
        }

        return { quat.x / length, quat.y / length, quat.z / length, quat.w / length };
    }

    Quat Conjugate(const Quat& quat)
    {
        return { -quat.x, -quat.y, -quat.z, quat.w };
    }

    Quat Multiply(const Quat& lhs, const Quat& rhs)
    {
        return {
            lhs.w * rhs.x + lhs.x * rhs.w + lhs.y * rhs.z - lhs.z * rhs.y,
            lhs.w * rhs.y - lhs.x * rhs.z + lhs.y * rhs.w + lhs.z * rhs.x,
            lhs.w * rhs.z + lhs.x * rhs.y - lhs.y * rhs.x + lhs.z * rhs.w,
            lhs.w * rhs.w - lhs.x * rhs.x - lhs.y * rhs.y - lhs.z * rhs.z
        };
    }

    Quat Nlerp(const Quat& from, const Quat& to, const float alpha)
    {
        const float dot = from.x * to.x + from.y * to.y + from.z * to.z + from.w * to.w;
        const float sign = dot < 0.f ? -1.f : 1.f;
        return Normalise({
            from.x + (to.x * sign - from.x) * alpha,
            from.y + (to.y * sign - from.y) * alpha,
            from.z + (to.z * sign - from.z) * alpha,
            from.w + (to.w * sign - from.w) * alpha
        });
    }

    Vec3 Rotate(const Quat& rotation, const Vec3& vec)
    {
        const Vec3 axis(rotation.x, rotation.y, rotation.z);
        const Vec3 cross = Cross(axis, vec) * 2.f;
        return vec + cross * rotation.w + Cross(axis, cross);
    }

    Quat QuatFromRotationVector(const Vec3& rotation)
    {
        const float angle = Magnitude(rotation);
        const float scale = angle > 1e-6f ? std::sin(angle * 0.5f) / angle : 0.5f;
        return Normalise({ rotation.x * scale, rotation.y * scale, rotation.z * scale, std::cos(angle * 0.5f) });
    }

    Vec3 RotationVectorFromQuat(const Quat& quat)
    {
        const float sign = quat.w < 0.f ? -1.f : 1.f;
        const Vec3 axis = Vec3(quat.x, quat.y, quat.z) * sign;
        const float length = Magnitude(axis);
        return length > 1e-6f ? axis * (2.f * std::atan2(length, quat.w * sign) / length) : axis * 2.f;
    }

    Quat QuatFromEuler(const Vec3& degrees)
    {
        const Vec3 half(Radians(degrees.x) * 0.5f, Radians(degrees.y) * 0.5f, Radians(degrees.z) * 0.5f);
        const Quat x(std::sin(half.x), 0.f, 0.f, std::cos(half.x));
        const Quat y(0.f, std::sin(half.y), 0.f, std::cos(half.y));
        const Quat z(0.f, 0.f, std::sin(half.z), std::cos(half.z));
        return Multiply(Multiply(x, y), z);
    }

    Vec3 EulerFromQuat(const Quat& quat)
    {
        const Vec3 x = Rotate(quat, { 1.f, 0.f, 0.f });
        const Vec3 y = Rotate(quat, { 0.f, 1.f, 0.f });
        const Vec3 z = Rotate(quat, { 0.f, 0.f, 1.f });
        const float pitch = std::atan2(z.x, std::sqrt(x.x * x.x + y.x * y.x));
        if (std::abs(z.x) > 0.99999f)
        {
            return { Degrees(std::atan2(y.z, y.y)), Degrees(pitch), 0.f };
        }
        return { Degrees(std::atan2(-z.y, z.z)), Degrees(pitch), Degrees(std::atan2(-y.x, x.x)) };
    }

    Mat4 ComposeTransform(const Vec3& position, const Quat& rotation, const Vec3& scale)
    {
        const float x = rotation.x;
        const float y = rotation.y;
        const float z = rotation.z;
        const float w = rotation.w;

        return {
            (1.f - 2.f * (y * y + z * z)) * scale.x, (2.f * (x * y + z * w)) * scale.x, (2.f * (x * z - y * w)) * scale.x, 0.f,
            (2.f * (x * y - z * w)) * scale.y, (1.f - 2.f * (x * x + z * z)) * scale.y, (2.f * (y * z + x * w)) * scale.y, 0.f,
            (2.f * (x * z + y * w)) * scale.z, (2.f * (y * z - x * w)) * scale.z, (1.f - 2.f * (x * x + y * y)) * scale.z, 0.f,
            position.x, position.y, position.z, 1.f
        };
    }

    void DecomposeTransform(const Mat4& transform, Vec3& position, Quat& rotation, Vec3& scale)
    {
        position = { transform[3].x, transform[3].y, transform[3].z };

        float columns[3][3];
        float lengths[3];
        for (int c = 0; c < 3; ++c)
        {
            columns[c][0] = transform[c].x;
            columns[c][1] = transform[c].y;
            columns[c][2] = transform[c].z;
            lengths[c] = std::sqrt(columns[c][0] * columns[c][0] + columns[c][1] * columns[c][1] + columns[c][2] * columns[c][2]);
        }

        const float determinant =
            columns[0][0] * (columns[1][1] * columns[2][2] - columns[1][2] * columns[2][1]) -
            columns[1][0] * (columns[0][1] * columns[2][2] - columns[0][2] * columns[2][1]) +
            columns[2][0] * (columns[0][1] * columns[1][2] - columns[0][2] * columns[1][1]);
        if (determinant < 0.f)
        {
            lengths[0] = -lengths[0];
        }
        scale = { lengths[0], lengths[1], lengths[2] };

        for (int c = 0; c < 3; ++c)
        {
            if (lengths[c] != 0.f)
            {
                for (float& value : columns[c])
                {
                    value /= lengths[c];
                }
            }
        }

        const float m00 = columns[0][0], m10 = columns[0][1], m20 = columns[0][2];
        const float m01 = columns[1][0], m11 = columns[1][1], m21 = columns[1][2];
        const float m02 = columns[2][0], m12 = columns[2][1], m22 = columns[2][2];

        const float trace = m00 + m11 + m22;
        if (trace > 0.f)
        {
            const float s = std::sqrt(trace + 1.f) * 2.f;
            rotation = { (m21 - m12) / s, (m02 - m20) / s, (m10 - m01) / s, 0.25f * s };
        }
        else if (m00 > m11 && m00 > m22)
        {
            const float s = std::sqrt(1.f + m00 - m11 - m22) * 2.f;
            rotation = { 0.25f * s, (m01 + m10) / s, (m02 + m20) / s, (m21 - m12) / s };
        }
        else if (m11 > m22)
        {
            const float s = std::sqrt(1.f + m11 - m00 - m22) * 2.f;
            rotation = { (m01 + m10) / s, 0.25f * s, (m12 + m21) / s, (m02 - m20) / s };
        }
        else
        {
            const float s = std::sqrt(1.f + m22 - m00 - m11) * 2.f;
            rotation = { (m02 + m20) / s, (m12 + m21) / s, 0.25f * s, (m10 - m01) / s };
        }
        rotation = Normalise(rotation);
    }
}
