#ifndef RASTER_H
#define RASTER_H

#include <stdint.h>
#include "pixel_shader.h"

// 頂点シェーダーと透視除算を終えた頂点。
typedef struct {
    float x, y;      // 画面上の位置 (ピクセル単位、左上が原点)
    float inv_w;     // 1 / w。深度テストと透視補正に使う
    Varyings var;    // この頂点での属性
} RasterVertex;

typedef struct {
    uint16_t *color;   // RGB565 のカラーバッファ
    float *depth;      // 1 / w を書く深度バッファ。大きいほど手前
    int width, height;
    uint32_t shaded;   // ピクセルシェーダーを呼んだ回数
} RenderTarget;

typedef Color (*PixelShaderFunc)(const Varyings *in, const Uniforms *u);

void raster_triangle(RenderTarget *rt, const RasterVertex *a, const RasterVertex *b,
                     const RasterVertex *c, PixelShaderFunc shader, const Uniforms *u);

// 0 ～ 1 の色を RGB565 にする。4 × 4 のディザで 16 ビット色の段差を目立たなくする。
static inline uint16_t pack_rgb565(Color c, int x, int y) {
    static const float bayer[4][4] = {
        {  0 / 16.0f,  8 / 16.0f,  2 / 16.0f, 10 / 16.0f },
        { 12 / 16.0f,  4 / 16.0f, 14 / 16.0f,  6 / 16.0f },
        {  3 / 16.0f, 11 / 16.0f,  1 / 16.0f,  9 / 16.0f },
        { 15 / 16.0f,  7 / 16.0f, 13 / 16.0f,  5 / 16.0f }
    };
    float d = bayer[y & 3][x & 3] + 1.0f / 32.0f;
    float r = c.r < 0.0f ? 0.0f : c.r > 1.0f ? 1.0f : c.r;
    float g = c.g < 0.0f ? 0.0f : c.g > 1.0f ? 1.0f : c.g;
    float b = c.b < 0.0f ? 0.0f : c.b > 1.0f ? 1.0f : c.b;
    return (uint16_t)((int)(r * 31.0f + d) << 11 | (int)(g * 63.0f + d) << 5 | (int)(b * 31.0f + d));
}

#endif
