#ifndef PIXEL_SHADER_H
#define PIXEL_SHADER_H

#include <stdbool.h>
#include <math.h>
#ifdef _arch_dreamcast
#include <dc/fmath.h>
#endif

typedef struct { float x, y, z; } Vec3;
typedef struct { float r, g, b; } Color;   // 0 ～ 1。1 を超えた分は書き込み時に切り捨てる

// GLSL の dot() や normalize() に相当する小さな関数。
static inline Vec3 vec3(float x, float y, float z) { return (Vec3){ x, y, z }; }
static inline Vec3 v3_add(Vec3 a, Vec3 b) { return vec3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline Vec3 v3_sub(Vec3 a, Vec3 b) { return vec3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline Vec3 v3_scale(Vec3 a, float s) { return vec3(a.x * s, a.y * s, a.z * s); }
static inline float v3_dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline Vec3 v3_normalize(Vec3 a) {
#ifdef _arch_dreamcast
    return v3_scale(a, frsqrt(v3_dot(a, a)));  // SH-4 の FSRRA 命令で 1/√x を求める
#else
    return v3_scale(a, 1.0f / sqrtf(v3_dot(a, a)));
#endif
}

// ラスタライザが三角形の内側で補間して、ピクセルシェーダーに渡す属性。
// GLSL の varying (in 変数) に相当する。raster.c はこれを float の並びとして補間する。
typedef struct {
    float u, v;                // テクスチャ座標
    Vec3 normal;               // 法線 (ワールド空間)。補間すると長さが 1 より短くなる
    Vec3 position;             // 表面の位置 (ワールド空間)
    float diffuse, specular;   // 頂点で計算した明るさ。PER VERTEX モードだけで使う
} Varyings;

#define NUM_VARYINGS ((int)(sizeof(Varyings) / sizeof(float)))

typedef enum {
    MODE_PER_PIXEL,    // 照明をピクセルごとに計算する
    MODE_PER_VERTEX,   // 照明を頂点で計算し、結果を補間するだけ (比較用)
    MODE_UV,           // 補間された UV をそのまま色として出す
    MODE_NORMAL,       // 補間された法線をそのまま色として出す
    MODE_COUNT
} ShadeMode;

// 1 フレームの間、全頂点・全ピクセルで共通の値。GLSL の uniform に相当する。
typedef struct {
    Vec3 light;                        // 点光源の位置 (ワールド空間)
    Vec3 eye;                          // カメラの位置 (ワールド空間)
    ShadeMode mode;
    bool texture, diffuse, specular;   // A・B・X ボタンで切り替える項
} Uniforms;

typedef struct { float diffuse, specular; } Lighting;

void shader_init(void);
Lighting light_point(Vec3 normal, Vec3 position, const Uniforms *u);
Color pixel_shader(const Varyings *in, const Uniforms *u);

#endif
