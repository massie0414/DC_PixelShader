// ピクセルシェーダー。三角形の内側の 1 ピクセルにつき 1 回、raster.c から呼ばれる。
#include <stdint.h>
#include "pixel_shader.h"

enum { TEX_SIZE = 64 };  // 2 のべき乗にして、繰り返しをビット演算で行う

// SH-4 が直接読むテクスチャなので、VRAM ではなくメインメモリに置く。
static uint16_t texels[TEX_SIZE][TEX_SIZE];

static const Color LIGHT_COLOR = { 1.00f, 0.95f, 0.85f };  // 点光源の色
static const Color AMBIENT     = { 0.10f, 0.13f, 0.22f };  // 光が届かない面の明るさ
static const float SPECULAR    = 0.85f;                    // 鏡面反射の強さ

static uint16_t to_rgb565(Color c) {
    return (uint16_t)((int)(c.r * 31.0f + 0.5f) << 11 |
                      (int)(c.g * 63.0f + 0.5f) << 5 |
                      (int)(c.b * 31.0f + 0.5f));
}

// 32 × 32 のタイルを 2 × 2 枚並べた模様。暗い目地で区切り、タイルの縁を少し暗くする。
void shader_init(void) {
    static const Color tile[2] = { { 0.96f, 0.55f, 0.24f }, { 0.22f, 0.64f, 0.80f } };
    for(int y = 0; y < TEX_SIZE; ++y) {
        for(int x = 0; x < TEX_SIZE; ++x) {
            int tx = x % 32, ty = y % 32;
            Color c = { 0.10f, 0.09f, 0.09f };
            if(tx >= 2 && ty >= 2) {
                float dx = fabsf(tx - 16.5f) / 14.5f, dy = fabsf(ty - 16.5f) / 14.5f;
                float edge = dx > dy ? dx : dy;
                float k = 1.0f - 0.22f * edge * edge * edge;
                c = tile[((x / 32) ^ (y / 32)) & 1];
                c = (Color){ c.r * k, c.g * k, c.b * k };
            }
            texels[y][x] = to_rgb565(c);
        }
    }
}

// GLSL の texture() に相当する。最近傍の 1 テクセルを読み、UV が 1 を超えたら繰り返す。
static Color texture_sample(float u, float v) {
    int x = (int)(u * TEX_SIZE) & (TEX_SIZE - 1);
    int y = (int)(v * TEX_SIZE) & (TEX_SIZE - 1);
    uint16_t c = texels[y][x];
    return (Color){ (c >> 11) * (1.0f / 31.0f),
                    ((c >> 5) & 63) * (1.0f / 63.0f),
                    (c & 31) * (1.0f / 31.0f) };
}

// 点光源の拡散反射 (ランバート) と鏡面反射 (ブリン・フォン)。
// PER PIXEL ではピクセルシェーダーが、PER VERTEX では頂点シェーダーが呼ぶ。
Lighting light_point(Vec3 n, Vec3 p, const Uniforms *u) {
    Lighting out = { 0.0f, 0.0f };
    Vec3 l = v3_normalize(v3_sub(u->light, p));   // 表面から光源へ
    float n_dot_l = v3_dot(n, l);
    if(n_dot_l <= 0.0f)
        return out;                                // 光源が面の裏側にある
    out.diffuse = n_dot_l;

    Vec3 v = v3_normalize(v3_sub(u->eye, p));     // 表面からカメラへ
    Vec3 h = v3_normalize(v3_add(l, v));           // L と V の中間の向き
    float s = v3_dot(n, h);
    if(s > 0.0f) {
        s *= s; s *= s; s *= s; s *= s; s *= s; s *= s;   // 6 回の 2 乗で s^64
        out.specular = s;
    }
    return out;
}

Color pixel_shader(const Varyings *in, const Uniforms *u) {
    // 確認用の表示。補間された属性がどう届いているかを色で見る。
    if(u->mode == MODE_UV)
        return (Color){ in->u - floorf(in->u), in->v - floorf(in->v), 0.25f };
    if(u->mode == MODE_NORMAL) {
        Vec3 n = v3_normalize(in->normal);
        return (Color){ 0.5f + 0.5f * n.x, 0.5f + 0.5f * n.y, 0.5f + 0.5f * n.z };
    }

    // 1. テクスチャ。補間された UV の位置の色を読む。
    Color albedo = u->texture ? texture_sample(in->u, in->v)
                              : (Color){ 0.78f, 0.78f, 0.78f };

    // 2. 照明。PER PIXEL ではこのピクセルの法線と位置から計算し直す。
    //    PER VERTEX では、頂点で計算済みの明るさを補間した値をそのまま使う。
    Lighting lit;
    if(u->mode == MODE_PER_PIXEL)
        lit = light_point(v3_normalize(in->normal), in->position, u);
    else
        lit = (Lighting){ in->diffuse, in->specular };

    // 3. 合成。色 = テクスチャ × (環境光 + 拡散光) + 鏡面光
    float s = u->specular ? SPECULAR * lit.specular : 0.0f;
    Color light = { 1.0f, 1.0f, 1.0f };
    if(u->diffuse)
        light = (Color){ AMBIENT.r + lit.diffuse * LIGHT_COLOR.r,
                         AMBIENT.g + lit.diffuse * LIGHT_COLOR.g,
                         AMBIENT.b + lit.diffuse * LIGHT_COLOR.b };
    return (Color){ albedo.r * light.r + s * LIGHT_COLOR.r,
                    albedo.g * light.g + s * LIGHT_COLOR.g,
                    albedo.b * light.b + s * LIGHT_COLOR.b };
}
