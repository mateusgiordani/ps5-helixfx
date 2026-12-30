// SPDX-License-Identifier: GPL-3.0-only
// Just enough GLSL in C++ to run the real hx_df.comp on the host (hx_df_test.cpp): run_hx_df_test.sh turns the shader's
// interface lines into plain globals (hx_df_comp.inc) and this header gives it its types and functions, so the test runs
// the shader's own source, not a copy of it. Needs -fsingle-precision-constant (GLSL's literals are floats).
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>
namespace hxglsl
{
typedef uint32_t uint;
struct bv { bool v[4]; int n; };
static inline bool any(bv b) { bool r = false; for (int i = 0; i < b.n; ++i) r = r || b.v[i]; return r; }
static inline bool all(bv b) { bool r = true; for (int i = 0; i < b.n; ++i) r = r && b.v[i]; return r; }
struct ivec2
{
    int x, y;
    ivec2(int a = 0) : x(a), y(a) {}
    ivec2(int a, int b) : x(a), y(b) {}
    explicit ivec2(struct vec2 f);
};
struct vec2
{
    float x, y;
    explicit vec2(float a = 0) : x(a), y(a) {}
    vec2(float a, float b) : x(a), y(b) {}
    explicit vec2(ivec2 i) : x((float)i.x), y((float)i.y) {}
};
inline ivec2::ivec2(vec2 f) : x((int)f.x), y((int)f.y) {}
struct vec3
{
    float r, g, b;
    explicit vec3(float a = 0) : r(a), g(a), b(a) {}
    vec3(float x, float y, float z) : r(x), g(y), b(z) {}
};
struct vec4
{
    union
    {
        struct { float x, y, z, w; };
        struct { float r, g, b, a; };
        vec3 rgb;
        vec2 xy;
    };
    vec4() : x(0), y(0), z(0), w(0) {}
    vec4(float p, float q, float s, float t) : x(p), y(q), z(s), w(t) {}
    vec4(vec3 c, float t) : x(c.r), y(c.g), z(c.b), w(t) {}
};
struct uvec4 { uint x, y, z, w; };
struct uvec3xy { ivec2 xy; };
static inline ivec2 operator+(ivec2 a, ivec2 b) { return {a.x + b.x, a.y + b.y}; }
static inline ivec2 operator*(int s, ivec2 a) { return {s * a.x, s * a.y}; }
static inline ivec2 operator-(ivec2 a, ivec2 b) { return {a.x - b.x, a.y - b.y}; }
static inline vec2 operator+(vec2 a, vec2 b) { return {a.x + b.x, a.y + b.y}; }
static inline vec2 operator+(vec2 a, float b) { return {a.x + b, a.y + b}; }
static inline vec2 operator-(vec2 a, vec2 b) { return {a.x - b.x, a.y - b.y}; }
static inline vec3 operator+(vec3 a, vec3 b) { return {a.r + b.r, a.g + b.g, a.b + b.b}; }
static inline vec3 operator-(vec3 a, vec3 b) { return {a.r - b.r, a.g - b.g, a.b - b.b}; }
static inline vec3 operator*(vec3 a, float s) { return {a.r * s, a.g * s, a.b * s}; }
static inline vec3 operator*(float s, vec3 a) { return a * s; }
static inline vec3 operator/(vec3 a, float s) { return {a.r / s, a.g / s, a.b / s}; }
static inline vec3 &operator+=(vec3 &a, vec3 b) { return a = a + b; }
static inline vec3 &operator*=(vec3 &a, float s) { return a = a * s; }
static inline float min(float a, float b) { return b < a ? b : a; }
static inline float max(float a, float b) { return a < b ? b : a; }
static inline int abs(int a) { return a < 0 ? -a : a; }
static inline float abs(float a) { return std::fabs(a); }
static inline vec2 abs(vec2 a) { return {abs(a.x), abs(a.y)}; }
static inline int min(int a, int b) { return b < a ? b : a; }
static inline ivec2 min(ivec2 a, ivec2 b) { return {min(a.x, b.x), min(a.y, b.y)}; }
static inline ivec2 clamp(ivec2 a, ivec2 l, ivec2 h)
{
    return {min(a.x < l.x ? l.x : a.x, h.x), min(a.y < l.y ? l.y : a.y, h.y)};
}
static inline vec3 min(vec3 a, vec3 b) { return {min(a.r, b.r), min(a.g, b.g), min(a.b, b.b)}; }
static inline vec3 max(vec3 a, vec3 b) { return {max(a.r, b.r), max(a.g, b.g), max(a.b, b.b)}; }
static inline float mix(float a, float b, float t) { return a + (b - a) * t; }
static inline float floor(float a) { return std::floor(a); }
static inline vec2 floor(vec2 a) { return {std::floor(a.x), std::floor(a.y)}; }
static inline float dot(vec3 a, vec3 b) { return a.r * b.r + a.g * b.g + a.b * b.b; }
static inline bool isinf(float a) { return std::isinf(a); }
static inline bv isnan(vec4 a) { return {{std::isnan(a.x), std::isnan(a.y), std::isnan(a.z), std::isnan(a.w)}, 4}; }
static inline bv isinf(vec4 a) { return {{std::isinf(a.x), std::isinf(a.y), std::isinf(a.z), std::isinf(a.w)}, 4}; }
static inline bv isnan(vec2 a) { return {{std::isnan(a.x), std::isnan(a.y), false, false}, 2}; }
static inline bv isinf(vec2 a) { return {{std::isinf(a.x), std::isinf(a.y), false, false}, 2}; }
static inline bv lessThan(ivec2 a, ivec2 b) { return {{a.x < b.x, a.y < b.y, false, false}, 2}; }
static inline bv lessThan(vec2 a, vec2 b) { return {{a.x < b.x, a.y < b.y, false, false}, 2}; }
static inline bv lessThanEqual(vec2 a, vec2 b) { return {{a.x <= b.x, a.y <= b.y, false, false}, 2}; }
static inline bv lessThanEqual(vec3 a, vec3 b) { return {{a.r <= b.r, a.g <= b.g, a.b <= b.b, false}, 3}; }
static inline bv greaterThanEqual(ivec2 a, ivec2 b) { return {{a.x >= b.x, a.y >= b.y, false, false}, 2}; }
static inline bv greaterThanEqual(vec2 a, vec2 b) { return {{a.x >= b.x, a.y >= b.y, false, false}, 2}; }

/* an RGBA16F store: to half and back, round to nearest even */
static inline float half(float f)
{
    if (!std::isfinite(f) || f == 0.0f) return f;
    int e;
    std::frexp(f, &e);
    const float unit = std::ldexp(1.0f, (e - 1 < -14 ? -14 : e - 1) - 10);
    const float r = std::nearbyint(f / unit) * unit;
    return std::fabs(r) >= 65520.0f ? std::copysign(INFINITY, f) : r;
}
struct texture2D
{
    int w = 0, h = 0;
    std::vector<vec4> t;
    long reads = 0;   /* texels read: what the pass costs (test_cost) */
    long outside = 0; /* fetches outside the image: undefined on the GPU, never made */
    void size(int x, int y, vec4 v = {}) { w = x, h = y, t.assign((size_t)x * y, v), outside = 0, reads = 0; }
    vec4 &at(int x, int y) { return t[(size_t)y * w + x]; }
};
typedef texture2D image2D;
static inline vec4 texelFetch(texture2D &i, ivec2 p, int)
{
    i.reads++;
    if (p.x < 0 || p.y < 0 || p.x >= i.w || p.y >= i.h) { i.outside++; return {}; }
    return i.at(p.x, p.y);
}
static inline ivec2 imageSize(const image2D &i) { return {i.w, i.h}; }
static inline void imageStore(image2D &i, ivec2 p, vec4 v)
{
    if (p.x < 0 || p.y < 0 || p.x >= i.w || p.y >= i.h) { i.outside++; return; }
    i.at(p.x, p.y) = vec4(half(v.x), half(v.y), half(v.z), half(v.w));
}
static uvec3xy gl_GlobalInvocationID;
#include "hx_df_comp.inc" /* the shader's own source */

/* one frame of the pass, its whole dispatch: `par` the 64 bytes hx_df_params makes */
static void frame(const uint8_t *par)
{
    static_assert(sizeof(P) == 64, "std140 block");
    memcpy((void *)&P, par, sizeof(P));
    filtered.size(colour.w, colour.h);
    history.size(colour.w, colour.h);
    for (int y = 0; y < (colour.h + 7) / 8 * 8; ++y)
        for (int x = 0; x < (colour.w + 7) / 8 * 8; ++x)
        {
            gl_GlobalInvocationID.xy = {x, y};
            shader_main();
        }
}
} // namespace hxglsl
