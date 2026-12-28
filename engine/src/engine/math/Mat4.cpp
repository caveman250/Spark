#include "Mat4.h"

#include "math.h"
#include "Vec3.h"
#include "engine/render/Renderer.h"

namespace se::math
{
    Mat4::Mat4()
        : m_Value { Vec4(1.f, 0, 0, 0), Vec4(0, 1.f, 0, 0), Vec4(0, 0, 1.f, 0), Vec4(0, 0, 0, 1.f) }
    {
    }

    Mat4::Mat4(const Mat4& other)
    {
        *this = other;
    }

    Mat4::Mat4(const float scalar)
        : m_Value { Vec4(scalar, 0, 0, 0), Vec4(0, scalar, 0, 0), Vec4(0, 0, scalar, 0), Vec4(0, 0, 0, scalar) }
    {
    }

    Mat4::Mat4(const float x0, const float y0, const float z0, const float w0,
                const float x1, const float y1, const float z1, const float w1,
                const float x2, const float y2, const float z2, const float w2,
                const float x3, const float y3, const float z3, const float w3)
        : m_Value { Vec4(x0, y0, z0, w0), Vec4(x1, y1, z1, w1), Vec4(x2, y2, z2, w2), Vec4(x3, y3, z3, w3) }
    {
    }

    Mat4::Mat4(const Vec4& v0, const Vec4& v1, const Vec4& v2, const Vec4& v3)
        : m_Value { v0, v1, v2, v3 }
    {
    }

    Vec4& Mat4::operator[](const size_t i)
    {
        return m_Value[i];
    }

    const Vec4& Mat4::operator[](const size_t i) const
    {
        return m_Value[i];
    }

    Mat4& Mat4::operator=(Mat4& m)
    {
        if (this == &m)
            return *this;

        m_Value[0] = m[0];
        m_Value[1] = m[1];
        m_Value[2] = m[2];
        m_Value[3] = m[3];
        return *this;
    }

    Mat4& Mat4::operator=(const Mat4& m)
    {
        if (this == &m)
            return *this;

        m_Value[0] = m[0];
        m_Value[1] = m[1];
        m_Value[2] = m[2];
        m_Value[3] = m[3];
        return *this;
    }

    Mat4& Mat4::operator+=(const Mat4& m)
    {
        m_Value[0] += m[0];
        m_Value[1] += m[1];
        m_Value[2] += m[2];
        m_Value[3] += m[3];
        return *this;
    }

    Mat4& Mat4::operator-=(const Mat4& m)
    {
        m_Value[0] -= m[0];
        m_Value[1] -= m[1];
        m_Value[2] -= m[2];
        m_Value[3] -= m[3];
        return *this;
    }

    Mat4& Mat4::operator*=(const Mat4& m)
    {
        return (*this = *this * m);
    }

    Mat4& Mat4::operator*=(const float scalar)
    {
        m_Value[0] *= scalar;
        m_Value[1] *= scalar;
        m_Value[2] *= scalar;
        m_Value[3] *= scalar;
        return *this;
    }

    Mat4& Mat4::operator/=(const Mat4& m)
    {
        return *this *= Inverse(m);
    }

    Mat4& Mat4::operator/=(const float scalar)
    {
        m_Value[0] /= scalar;
        m_Value[1] /= scalar;
        m_Value[2] /= scalar;
        m_Value[3] /= scalar;
        return *this;
    }

    Mat4 operator+(const Mat4& lhs, const Mat4& rhs)
    {
        Mat4 temp(lhs);
        return temp += rhs;
    }

    Mat4 operator-(const Mat4& lhs, const Mat4& rhs)
    {
        Mat4 temp(lhs);
        return temp -= rhs;
    }

    Mat4 operator*(const Mat4& lhs, const float scalar)
    {
        Mat4 temp(lhs);
        return temp *= scalar;
    }

    Vec4 operator*(const Mat4& lhs,
        const Vec4& rhs)
    {
        Vec4 const Mov0(rhs[0]);
        Vec4 const Mov1(rhs[1]);
        Vec4 const Mul0 = lhs[0] * Mov0;
        Vec4 const Mul1 = lhs[1] * Mov1;
        Vec4 const Add0 = Mul0 + Mul1;
        Vec4 const Mov2(rhs[2]);
        Vec4 const Mov3(rhs[3]);
        Vec4 const Mul2 = lhs[2] * Mov2;
        Vec4 const Mul3 = lhs[3] * Mov3;
        Vec4 const Add1 = Mul2 + Mul3;
        Vec4 const Add2 = Add0 + Add1;
        return Add2;
    }

    Mat4 operator/(const Mat4& lhs, const Mat4& rhs)
    {
        Mat4 temp(lhs);
        return temp /= rhs;
    }

    Mat4 operator/(const Mat4& lhs, const float scalar)
    {
        Mat4 temp(lhs);
        return temp /= scalar;
    }

    Mat4 operator-(const Mat4& m)
    {
        return { -m[0], -m[1], -m[2], -m[3] };
    }

    Mat4 operator*(const Mat4& lhs, const Mat4& rhs)
    {
        const Vec4& a0 = lhs[0];
        const Vec4& a1 = lhs[1];
        const Vec4& a2 = lhs[2];
        const Vec4& a3 = lhs[3];

        const Vec4& b0 = rhs[0];
        const Vec4& b1 = rhs[1];
        const Vec4& b2 = rhs[2];
        const Vec4& b3 = rhs[3];

        Mat4 ret;
        ret[0] = a3 * b0.w + a2 * b0.z + a1 * b0.y + a0 * b0.x;
        ret[1] = a3 * b1.w + a2 * b1.z + a1 * b1.y + a0 * b1.x;
        ret[2] = a3 * b2.w + a2 * b2.z + a1 * b2.y + a0 * b2.x;
        ret[3] = a3 * b3.w + a2 * b3.z + a1 * b3.y + a0 * b3.x;

        return ret;
    }

    bool operator==(const Mat4& lhs, const Mat4& rhs)
    {
        return (lhs[0] == rhs[0]) && (lhs[1] == rhs[1]) && (lhs[2] == rhs[2]) && (lhs[3] == rhs[3]);
    }

    bool operator!=(const Mat4& lhs, const Mat4& rhs)
    {
        return (lhs[0] != rhs[0]) || (lhs[1] != rhs[1]) || (lhs[2] != rhs[2]) || (lhs[3] != rhs[3]);
    }

    Mat4 Inverse(const Mat4& m)
    {
        float co00 = m[2][2] * m[3][3] - m[3][2] * m[2][3];
        float co02 = m[1][2] * m[3][3] - m[3][2] * m[1][3];
        float co03 = m[1][2] * m[2][3] - m[2][2] * m[1][3];

        float co04 = m[2][1] * m[3][3] - m[3][1] * m[2][3];
        float co06 = m[1][1] * m[3][3] - m[3][1] * m[1][3];
        float co07 = m[1][1] * m[2][3] - m[2][1] * m[1][3];

        float co08 = m[2][1] * m[3][2] - m[3][1] * m[2][2];
        float co10 = m[1][1] * m[3][2] - m[3][1] * m[1][2];
        float co11 = m[1][1] * m[2][2] - m[2][1] * m[1][2];

        float co12 = m[2][0] * m[3][3] - m[3][0] * m[2][3];
        float co14 = m[1][0] * m[3][3] - m[3][0] * m[1][3];
        float co15 = m[1][0] * m[2][3] - m[2][0] * m[1][3];

        float co16 = m[2][0] * m[3][2] - m[3][0] * m[2][2];
        float co17 = m[1][0] * m[3][2] - m[3][0] * m[1][2];
        float co19 = m[1][0] * m[2][2] - m[2][0] * m[1][2];

        float co20 = m[2][0] * m[3][1] - m[3][0] * m[2][1];
        float co22 = m[1][0] * m[3][1] - m[3][0] * m[1][1];
        float co23 = m[1][0] * m[2][1] - m[2][0] * m[1][1];

        Vec4 f0(co00, co00, co02, co03);
        Vec4 f1(co04, co04, co06, co07);
        Vec4 f2(co08, co08, co10, co11);
        Vec4 f3(co12, co12, co14, co15);
        Vec4 f4(co16, co16, co17, co19);
        Vec4 f5(co20, co20, co22, co23);

        Vec4 v0(m[1][0], m[0][0], m[0][0], m[0][0]);
        Vec4 v1(m[1][1], m[0][1], m[0][1], m[0][1]);
        Vec4 v2(m[1][2], m[0][2], m[0][2], m[0][2]);
        Vec4 v3(m[1][3], m[0][3], m[0][3], m[0][3]);

        Vec4 inv0(v1 * f0 - v2 * f1 + v3 * f2);
        Vec4 inv1(v0 * f0 - v2 * f3 + v3 * f4);
        Vec4 inv2(v0 * f1 - v1 * f3 + v3 * f5);
        Vec4 iv3(v0 * f2 - v1 * f4 + v2 * f5);

        Vec4 signA(+1, -1, +1, -1);
        Vec4 signB(-1, +1, -1, +1);
        Mat4 inv(inv0 * signA, inv1 * signB, inv2 * signA, iv3 * signB);

        Vec4 r0(inv[0][0], inv[1][0], inv[2][0], inv[3][0]);

        Vec4 dot0(m[0] * r0);
        float dot1 = (dot0.x + dot0.y) + (dot0.z + dot0.w);

        float oneOverDeterminant = static_cast<float>(1) / dot1;

        return inv * oneOverDeterminant;
    }

    Mat4 Perspective(const float fovY,
                 const float aspect,
                 const float zNear,
                 const float zFar)
    {
        SPARK_ASSERT(!FloatEqual(aspect, 0.f));
        float const tanHalfFovY = tan(fovY / 2.f);

        Mat4 ret(0.f);
        ret[0][0] = 1.f / (aspect * tanHalfFovY);
        ret[1][1] = 1.f / (tanHalfFovY);

        const auto renderer = render::Renderer::Get<render::Renderer>();
        if (renderer->GetRenderAPIType() != render::RenderAPI::OpenGL)
        {
            ret[2][2] = zFar / (zNear - zFar);
            ret[2][3] = -1.f;
            ret[3][2] = (zFar * zNear) / (zNear - zFar);
        }
        else
        {
            ret[2][2] = -(zFar + zNear) / (zFar - zNear);
            ret[2][3] = -1.f;
            ret[3][2] = -(2.f * zFar * zNear) / (zFar - zNear);
        }

        return ret;
    }

    Mat4 LookAt(const Vec3& eye, const Vec3& center, const Vec3& up)
    {
        const Vec3 f(Normalized(center - eye));
        const Vec3 s(Normalized(Cross(f, up)));
        const Vec3 u(Cross(s, f));

        Mat4 ret(1);
        ret[0][0] = s.x;
        ret[1][0] = s.y;
        ret[2][0] = s.z;
        ret[0][1] = u.x;
        ret[1][1] = u.y;
        ret[2][1] = u.z;
        ret[0][2] = -f.x;
        ret[1][2] = -f.y;
        ret[2][2] = -f.z;
        ret[3][0] = -Dot(s, eye);
        ret[3][1] = -Dot(u, eye);
        ret[3][2] = Dot(f, eye);
        return ret;
    }

    Mat4 Translation(const Vec3& translation)
    {
        Mat4 ret;
        ret[3] = ret[0] * translation[0] + ret[1] * translation[1] + ret[2] * translation[2] + ret[3];
        return ret;
    }

    Mat4 Scale(const Vec3& scale)
    {
        return { scale.x,    0.f,           0.f,        0.f,
                   0.f,         scale.y,        0.f,        0.f,
                   0.f,         0.f,            scale.z,    0.f,
                   0.f,         0.f,            0.f,        1.f };
    }

    Mat4 Rotation(const Vec3& euler)
    {
        float c1 = std::cos(Radians(-euler.x));
        float c2 = std::cos(Radians(-euler.y));
        float c3 = std::cos(Radians(-euler.z));
        float s1 = std::sin(Radians(-euler.x));
        float s2 = std::sin(Radians(-euler.y));
        float s3 = std::sin(Radians(-euler.z));

        Mat4 rot;
        rot[0][0] = c2 * c3;
        rot[0][1] =-c1 * s3 + s1 * s2 * c3;
        rot[0][2] = s1 * s3 + c1 * s2 * c3;
        rot[0][3] = 0.f;
        rot[1][0] = c2 * s3;
        rot[1][1] = c1 * c3 + s1 * s2 * s3;
        rot[1][2] =-s1 * c3 + c1 * s2 * s3;
        rot[1][3] = 0.f;
        rot[2][0] =-s2;
        rot[2][1] = s1 * c2;
        rot[2][2] = c1 * c2;
        rot[2][3] = 0.f;
        rot[3][0] = 0.f;
        rot[3][1] = 0.f;
        rot[3][2] = 0.f;
        rot[3][3] = 1.f;

        return rot;
    }

    Mat4 Rotate(const Mat4& m, const float angle, const Vec3& v)
    {
        const float a = angle;
        const float c = cos(a);
        const float s = sin(a);

        Vec3 axis(Normalized(v));
        Vec3 temp((1.f - c) * axis);

        Mat4 rot;
        rot[0][0] = c + temp[0] * axis[0];
        rot[0][1] = temp[0] * axis[1] + s * axis[2];
        rot[0][2] = temp[0] * axis[2] - s * axis[1];

        rot[1][0] = temp[1] * axis[0] - s * axis[2];
        rot[1][1] = c + temp[1] * axis[1];
        rot[1][2] = temp[1] * axis[2] + s * axis[0];

        rot[2][0] = temp[2] * axis[0] + s * axis[1];
        rot[2][1] = temp[2] * axis[1] - s * axis[0];
        rot[2][2] = c + temp[2] * axis[2];

        Mat4 ret;
        ret[0] = m[0] * rot[0][0] + m[1] * rot[0][1] + m[2] * rot[0][2];
        ret[1] = m[0] * rot[1][0] + m[1] * rot[1][1] + m[2] * rot[1][2];
        ret[2] = m[0] * rot[2][0] + m[1] * rot[2][1] + m[2] * rot[2][2];
        ret[3] = m[3];
        return ret;
    }

    Vec3 UnProject(const Vec3& windowPos,
               const Mat4& view,
               const Mat4& proj,
               const Vec4& viewport)
    {
        const Mat4 invVP = Inverse(proj * view);
        Vec4 ndc;
        ndc.x = (windowPos.x - viewport[0]) / viewport[2] * 2.0f - 1.0f;
        ndc.y = (windowPos.y - viewport[1]) / viewport[3] * 2.0f - 1.0f;

#if OPENGL_RENDERER
        ndc.z = windowPos.z * 2.0f - 1.0f;
#else
        ndc.z = windowPos.z;
#endif

        ndc.w = 1.0f;
        Vec4 world = invVP * ndc;
        if (std::abs(world.w) > FLT_EPSILON)
        {
            world /= world.w;
        }

        return Vec3(world.x, world.y, world.z);
    }

    Mat4 Ortho(const float left,
               const float right,
               const float bottom,
               const float top,
               const float zNear,
               const float zFar)
    {
        Mat4 ret(1.f);
        ret[0][0] = 2.f / (right - left);
        ret[1][1] = 2.f / (top - bottom);
        ret[3][0] = -(right + left) / (right - left);
        ret[3][1] = -(top + bottom) / (top - bottom);

        const auto renderer = render::Renderer::Get<render::Renderer>();
        if (renderer->GetRenderAPIType() != render::RenderAPI::OpenGL)
        {
            ret[2][2] = -1.f / (zFar - zNear);
            ret[3][2] = -zNear / (zFar - zNear);
        }
        else
        {
            ret[2][2] = -2.f / (zFar - zNear);
            ret[3][2] = -(zFar + zNear) / (zFar - zNear);
        }

        return ret;
    }

    Mat4 Transform(const Vec3& translation, const Vec3& euler, const Vec3& scale)
    {
        return Translation(translation) * Rotation(euler) * Scale(scale);
    }

    Mat4 Transpose(const Mat4& m)
    {
        return {
            m[0][0], m[1][0], m[2][0], m[3][0],
            m[0][1], m[1][1], m[2][1], m[3][1],
            m[0][2], m[1][2], m[2][2], m[3][2],
            m[0][3], m[1][3], m[2][3], m[3][3]
        };
    }
}
