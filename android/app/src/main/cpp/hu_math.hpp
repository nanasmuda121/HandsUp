#pragma once
#include <cmath>
#include <cstdint>
#include <algorithm>

namespace hu {

constexpr float kPi = 3.14159265358979323846f;
inline float ClampF(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float LerpF(float a, float b, float t) { return a + (b - a) * t; }
inline float Rad(float deg) { return deg * (kPi / 180.0f); }
inline float Deg(float rad) { return rad * (180.0f / kPi); }

struct Vec2 {
    float x = 0, y = 0;
    Vec2() = default;
    Vec2(float x_, float y_) : x(x_), y(y_) {}
    Vec2 operator+(const Vec2& o) const { return {x + o.x, y + o.y}; }
    Vec2 operator-(const Vec2& o) const { return {x - o.x, y - o.y}; }
    Vec2 operator*(float s) const { return {x * s, y * s}; }
    float LenSq() const { return x * x + y * y; }
    float Len() const { return std::sqrt(LenSq()); }
};

struct Vec3 {
    float x = 0, y = 0, z = 0;
    Vec3() = default;
    Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator-() const { return {-x, -y, -z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    Vec3& operator-=(const Vec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    float Dot(const Vec3& o) const { return x * o.x + y * o.y + z * o.z; }
    Vec3 Cross(const Vec3& o) const {
        return {y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x};
    }
    float LenSq() const { return x * x + y * y + z * z; }
    float Len() const { return std::sqrt(LenSq()); }
    Vec3 Normalized() const {
        float l = Len();
        return l > 1e-6f ? Vec3{x / l, y / l, z / l} : Vec3{0, 1, 0};
    }
    static Vec3 Lerp(const Vec3& a, const Vec3& b, float t) {
        return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
    }
};

struct Vec4 {
    float x = 0, y = 0, z = 0, w = 0;
    Vec4() = default;
    Vec4(float x_, float y_, float z_, float w_) : x(x_), y(y_), z(z_), w(w_) {}
};

struct Quat {
    float x = 0, y = 0, z = 0, w = 1;
    static Quat Identity() { return {0, 0, 0, 1}; }
    Quat Normalized() const {
        float l = std::sqrt(x * x + y * y + z * z + w * w);
        return l > 1e-6f ? Quat{x / l, y / l, z / l, w / l} : Identity();
    }
    Quat operator*(const Quat& b) const {
        return {
            w * b.x + x * b.w + y * b.z - z * b.y,
            w * b.y - x * b.z + y * b.w + z * b.x,
            w * b.z + x * b.y - y * b.x + z * b.w,
            w * b.w - x * b.x - y * b.y - z * b.z
        };
    }
    Vec3 Rotate(const Vec3& v) const {
        Vec3 u{x, y, z};
        float s = w;
        return u * (2.0f * u.Dot(v)) + v * (s * s - u.Dot(u)) + u.Cross(v) * (2.0f * s);
    }
    static Quat FromAxisAngle(const Vec3& axis, float rad) {
        Vec3 a = axis.Normalized();
        float h = rad * 0.5f;
        float s = std::sin(h);
        return {a.x * s, a.y * s, a.z * s, std::cos(h)};
    }
    static Quat Slerp(const Quat& a, const Quat& b, float t) {
        Quat q1 = a.Normalized();
        Quat q2 = b.Normalized();
        float d = q1.x * q2.x + q1.y * q2.y + q1.z * q2.z + q1.w * q2.w;
        if (d < 0.0f) { q2 = {-q2.x, -q2.y, -q2.z, -q2.w}; d = -d; }
        if (d > 0.9995f) {
            return Quat{q1.x + (q2.x - q1.x) * t, q1.y + (q2.y - q1.y) * t,
                        q1.z + (q2.z - q1.z) * t, q1.w + (q2.w - q1.w) * t}.Normalized();
        }
        float th = std::acos(ClampF(d, -1.0f, 1.0f));
        float sn = std::sin(th);
        float w0 = std::sin((1.0f - t) * th) / sn;
        float w1 = std::sin(t * th) / sn;
        return Quat{q1.x * w0 + q2.x * w1, q1.y * w0 + q2.y * w1,
                    q1.z * w0 + q2.z * w1, q1.w * w0 + q2.w * w1}.Normalized();
    }
};

struct Mat4 {
    float m[16]{}; // column-major
    static Mat4 Identity() {
        Mat4 r{};
        r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1.0f;
        return r;
    }
    static Mat4 Translate(const Vec3& t) {
        Mat4 r = Identity();
        r.m[12] = t.x; r.m[13] = t.y; r.m[14] = t.z;
        return r;
    }
    static Mat4 Scale(const Vec3& s) {
        Mat4 r{};
        r.m[0] = s.x; r.m[5] = s.y; r.m[10] = s.z; r.m[15] = 1.0f;
        return r;
    }
    static Mat4 RotateY(float rad) {
        Mat4 r = Identity();
        float c = std::cos(rad), s = std::sin(rad);
        r.m[0] = c;  r.m[8] = s;
        r.m[2] = -s; r.m[10] = c;
        return r;
    }
    static Mat4 RotateX(float rad) {
        Mat4 r = Identity();
        float c = std::cos(rad), s = std::sin(rad);
        r.m[5] = c; r.m[9] = -s;
        r.m[6] = s; r.m[10] = c;
        return r;
    }
    static Mat4 FromQuat(const Quat& q) {
        Quat n = q.Normalized();
        float xx = n.x * n.x, yy = n.y * n.y, zz = n.z * n.z;
        float xy = n.x * n.y, xz = n.x * n.z, yz = n.y * n.z;
        float wx = n.w * n.x, wy = n.w * n.y, wz = n.w * n.z;
        Mat4 r = Identity();
        r.m[0] = 1 - 2 * (yy + zz); r.m[4] = 2 * (xy - wz);     r.m[8]  = 2 * (xz + wy);
        r.m[1] = 2 * (xy + wz);     r.m[5] = 1 - 2 * (xx + zz); r.m[9]  = 2 * (yz - wx);
        r.m[2] = 2 * (xz - wy);     r.m[6] = 2 * (yz + wx);     r.m[10] = 1 - 2 * (xx + yy);
        return r;
    }
    static Mat4 TRS(const Vec3& t, const Quat& q, const Vec3& s) {
        Mat4 r = FromQuat(q);
        r.m[0] *= s.x; r.m[1] *= s.x; r.m[2] *= s.x;
        r.m[4] *= s.y; r.m[5] *= s.y; r.m[6] *= s.y;
        r.m[8] *= s.z; r.m[9] *= s.z; r.m[10] *= s.z;
        r.m[12] = t.x; r.m[13] = t.y; r.m[14] = t.z;
        return r;
    }
    Mat4 operator*(const Mat4& b) const {
        Mat4 r{};
        for (int c = 0; c < 4; ++c) {
            for (int row = 0; row < 4; ++row) {
                r.m[c * 4 + row] =
                    m[0 * 4 + row] * b.m[c * 4 + 0] +
                    m[1 * 4 + row] * b.m[c * 4 + 1] +
                    m[2 * 4 + row] * b.m[c * 4 + 2] +
                    m[3 * 4 + row] * b.m[c * 4 + 3];
            }
        }
        return r;
    }
    Vec3 TransformPoint(const Vec3& p) const {
        return {
            m[0] * p.x + m[4] * p.y + m[8]  * p.z + m[12],
            m[1] * p.x + m[5] * p.y + m[9]  * p.z + m[13],
            m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14]
        };
    }
    static Mat4 Perspective(float fovYRad, float aspect, float zn, float zf) {
        Mat4 r{};
        float f = 1.0f / std::tan(fovYRad * 0.5f);
        r.m[0] = f / std::max(0.1f, aspect);
        r.m[5] = f;
        r.m[10] = (zf + zn) / (zn - zf);
        r.m[11] = -1.0f;
        r.m[14] = (2.0f * zf * zn) / (zn - zf);
        return r;
    }
    static Mat4 Ortho(float l, float r_, float b, float t, float zn, float zf) {
        Mat4 r = Identity();
        r.m[0] = 2.0f / (r_ - l);
        r.m[5] = 2.0f / (t - b);
        r.m[10] = -2.0f / (zf - zn);
        r.m[12] = -(r_ + l) / (r_ - l);
        r.m[13] = -(t + b) / (t - b);
        r.m[14] = -(zf + zn) / (zf - zn);
        return r;
    }
    static Mat4 LookAt(const Vec3& eye, const Vec3& center, const Vec3& up) {
        Vec3 f = (center - eye).Normalized();
        Vec3 s = f.Cross(up).Normalized();
        Vec3 u = s.Cross(f);
        Mat4 r = Identity();
        r.m[0] = s.x;  r.m[4] = s.y;  r.m[8]  = s.z;
        r.m[1] = u.x;  r.m[5] = u.y;  r.m[9]  = u.z;
        r.m[2] = -f.x; r.m[6] = -f.y; r.m[10] = -f.z;
        r.m[12] = -s.Dot(eye);
        r.m[13] = -u.Dot(eye);
        r.m[14] = f.Dot(eye);
        return r;
    }
};

} // namespace hu
