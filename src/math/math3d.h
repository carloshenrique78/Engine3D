#pragma once

#include "../core/types.h"
#include <cmath>

constexpr f32 PI32 = 3.14159265358979323846f;
constexpr f32 DEG2RAD = PI32 / 180.0f;

struct Vec2 {
    f32 x = 0.0f, y = 0.0f;
};

struct Vec3 {
    f32 x = 0.0f, y = 0.0f, z = 0.0f;
};

struct Vec4 {
    f32 x = 0.0f, y = 0.0f, z = 0.0f, w = 1.0f;
};

struct AABB {
    Vec3 min{};
    Vec3 max{};
};

// Matriz 4x4 column-major (m[col][row])
struct Mat4 {
    f32 m[4][4]{};
};

inline f32 clampf(f32 v, f32 lo, f32 hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

inline f32 lerpf(f32 a, f32 b, f32 t) {
    return a + (b - a) * t;
}

inline Vec3 vec3_add(Vec3 a, Vec3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
inline Vec3 vec3_sub(Vec3 a, Vec3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
inline Vec3 vec3_mul(Vec3 a, f32 s)  { return { a.x * s, a.y * s, a.z * s }; }
inline Vec3 vec3_min(Vec3 a, Vec3 b) { return { a.x < b.x ? a.x : b.x, a.y < b.y ? a.y : b.y, a.z < b.z ? a.z : b.z }; }
inline Vec3 vec3_max(Vec3 a, Vec3 b) { return { a.x > b.x ? a.x : b.x, a.y > b.y ? a.y : b.y, a.z > b.z ? a.z : b.z }; }

inline f32 vec3_dot(Vec3 a, Vec3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

inline Vec3 vec3_cross(Vec3 a, Vec3 b) {
    return {
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x
    };
}

inline f32 vec3_length(Vec3 v) {
    return std::sqrt(vec3_dot(v, v));
}

inline Vec3 vec3_normalize(Vec3 v) {
    f32 len = vec3_length(v);
    if (len <= 1e-6f) return { 0.0f, 0.0f, 0.0f };
    f32 inv = 1.0f / len;
    return { v.x * inv, v.y * inv, v.z * inv };
}

inline Mat4 mat4_identity() {
    Mat4 r{};
    r.m[0][0] = 1.0f;
    r.m[1][1] = 1.0f;
    r.m[2][2] = 1.0f;
    r.m[3][3] = 1.0f;
    return r;
}

inline Mat4 mat4_mul(const Mat4& a, const Mat4& b) {
    Mat4 r{};
    for (i32 col = 0; col < 4; ++col) {
        for (i32 row = 0; row < 4; ++row) {
            r.m[col][row] =
                a.m[0][row] * b.m[col][0] +
                a.m[1][row] * b.m[col][1] +
                a.m[2][row] * b.m[col][2] +
                a.m[3][row] * b.m[col][3];
        }
    }
    return r;
}

inline Vec4 mat4_mul_vec4(const Mat4& m, Vec4 v) {
    return {
        m.m[0][0] * v.x + m.m[1][0] * v.y + m.m[2][0] * v.z + m.m[3][0] * v.w,
        m.m[0][1] * v.x + m.m[1][1] * v.y + m.m[2][1] * v.z + m.m[3][1] * v.w,
        m.m[0][2] * v.x + m.m[1][2] * v.y + m.m[2][2] * v.z + m.m[3][2] * v.w,
        m.m[0][3] * v.x + m.m[1][3] * v.y + m.m[2][3] * v.z + m.m[3][3] * v.w
    };
}

inline Vec3 mat4_transform_point(const Mat4& m, Vec3 p) {
    Vec4 r = mat4_mul_vec4(m, { p.x, p.y, p.z, 1.0f });
    return { r.x, r.y, r.z };
}

inline Mat4 mat4_translate(Vec3 t) {
    Mat4 r = mat4_identity();
    r.m[3][0] = t.x;
    r.m[3][1] = t.y;
    r.m[3][2] = t.z;
    return r;
}

inline Mat4 mat4_scale(Vec3 s) {
    Mat4 r{};
    r.m[0][0] = s.x;
    r.m[1][1] = s.y;
    r.m[2][2] = s.z;
    r.m[3][3] = 1.0f;
    return r;
}

inline Mat4 mat4_rotate_x(f32 rad) {
    Mat4 r = mat4_identity();
    f32 c = std::cos(rad), s = std::sin(rad);
    r.m[1][1] = c;  r.m[2][1] = -s;
    r.m[1][2] = s;  r.m[2][2] = c;
    return r;
}

inline Mat4 mat4_rotate_y(f32 rad) {
    Mat4 r = mat4_identity();
    f32 c = std::cos(rad), s = std::sin(rad);
    r.m[0][0] = c;  r.m[2][0] = s;
    r.m[0][2] = -s; r.m[2][2] = c;
    return r;
}

inline Mat4 mat4_rotate_z(f32 rad) {
    Mat4 r = mat4_identity();
    f32 c = std::cos(rad), s = std::sin(rad);
    r.m[0][0] = c;  r.m[1][0] = -s;
    r.m[0][1] = s;  r.m[1][1] = c;
    return r;
}

// Matriz Model: T * Ry * Rx * Rz * S
inline Mat4 mat4_trs(Vec3 pos, Vec3 rot_rad, Vec3 scale) {
    Mat4 t = mat4_translate(pos);
    Mat4 ry = mat4_rotate_y(rot_rad.y);
    Mat4 rx = mat4_rotate_x(rot_rad.x);
    Mat4 rz = mat4_rotate_z(rot_rad.z);
    Mat4 s = mat4_scale(scale);
    return mat4_mul(t, mat4_mul(ry, mat4_mul(rx, mat4_mul(rz, s))));
}

// Camera Right-Handed (Y para cima, -Z para frente em espaco de visao)
inline Mat4 mat4_look_at(Vec3 eye, Vec3 target, Vec3 world_up) {
    Vec3 f = vec3_normalize(vec3_sub(target, eye));
    Vec3 r = vec3_normalize(vec3_cross(f, world_up));
    Vec3 u = vec3_cross(r, f);

    Mat4 res = mat4_identity();
    res.m[0][0] = r.x; res.m[1][0] = r.y; res.m[2][0] = r.z;
    res.m[0][1] = u.x; res.m[1][1] = u.y; res.m[2][1] = u.z;
    res.m[0][2] = -f.x; res.m[1][2] = -f.y; res.m[2][2] = -f.z;

    res.m[3][0] = -vec3_dot(r, eye);
    res.m[3][1] = -vec3_dot(u, eye);
    res.m[3][2] =  vec3_dot(f, eye);
    return res;
}

// Projecao perspectiva com profundidade mapeada para [0, 1] (z_clip in [0, w_clip])
inline Mat4 mat4_perspective(f32 fov_y_rad, f32 aspect, f32 z_near, f32 z_far) {
    f32 f = 1.0f / std::tan(fov_y_rad * 0.5f);
    f32 a = z_far / (z_far - z_near);
    f32 b = -(z_far * z_near) / (z_far - z_near);

    Mat4 res{};
    res.m[0][0] = f / aspect;
    res.m[1][1] = f;
    res.m[2][2] = -a;
    res.m[2][3] = -1.0f;
    res.m[3][2] = b;
    return res;
}

// Calcula vetores forward, right e up da camera a partir de yaw e pitch
inline void camera_basis(f32 yaw, f32 pitch, Vec3* out_forward, Vec3* out_right, Vec3* out_up) {
    f32 cp = std::cos(pitch);
    Vec3 f = vec3_normalize({
        std::cos(yaw) * cp,
        std::sin(pitch),
        std::sin(yaw) * cp
    });
    Vec3 r = vec3_normalize(vec3_cross(f, { 0.0f, 1.0f, 0.0f }));
    Vec3 u = vec3_cross(r, f);
    if (out_forward) *out_forward = f;
    if (out_right)   *out_right = r;
    if (out_up)      *out_up = u;
}