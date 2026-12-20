// ソフトウェアのラスタライザ。GPU なら固定機能が行う処理を SH-4 で再現する。
//   1. 三角形が覆うピクセルを探す
//   2. そのピクセルの位置で、3 頂点の属性を補間する
//   3. 深度テストに通ったピクセルだけピクセルシェーダーを呼び、返った色を書く
#include <math.h>
#include "raster.h"

// 補間では属性の意味を区別しない。Varyings を float の配列として扱う。
typedef union {
    Varyings v;
    float f[NUM_VARYINGS];
} VaryingArray;

void raster_triangle(RenderTarget *rt, const RasterVertex *a, const RasterVertex *b,
                     const RasterVertex *c, PixelShaderFunc shader, const Uniforms *u) {
    // 符号付き面積。Y が下向きの画面では、表から見て反時計回りの三角形が負になる。
    float e1x = b->x - a->x, e1y = b->y - a->y;
    float e2x = c->x - a->x, e2y = c->y - a->y;
    float area = e1x * e2y - e2x * e1y;
    if(area >= 0.0f)
        return;                       // 裏向きと面積 0 の三角形は描かない
    float inv_area = 1.0f / area;

    // 補間する量 q を平面の式 q(x, y) = q(a) + dq/dx * (x - a.x) + dq/dy * (y - a.y) で表す。
    // 透視補正のため、画面上で線形に補間するのは 1/w と「属性 / w」の 2 種類。
    enum { N = NUM_VARYINGS };
    VaryingArray va = { .v = a->var }, vb = { .v = b->var }, vc = { .v = c->var };
    float q0[N], dqdx[N], dqdy[N];
    for(int i = 0; i < N; ++i) {
        float qa = va.f[i] * a->inv_w;
        float d1 = vb.f[i] * b->inv_w - qa;
        float d2 = vc.f[i] * c->inv_w - qa;
        q0[i] = qa;
        dqdx[i] = (d1 * e2y - d2 * e1y) * inv_area;
        dqdy[i] = (d2 * e1x - d1 * e2x) * inv_area;
    }
    float dw1 = b->inv_w - a->inv_w, dw2 = c->inv_w - a->inv_w;
    float dwdx = (dw1 * e2y - dw2 * e1y) * inv_area;
    float dwdy = (dw2 * e1x - dw1 * e2x) * inv_area;

    // 頂点を上から順に並べる。左右の境界は、上→下の長い辺と、上→中・中→下の短い辺。
    const RasterVertex *top = a, *mid = b, *bot = c, *tmp;
    if(mid->y < top->y) { tmp = top; top = mid; mid = tmp; }
    if(bot->y < mid->y) { tmp = mid; mid = bot; bot = tmp; }
    if(mid->y < top->y) { tmp = top; top = mid; mid = tmp; }
    float long_slope  = (bot->x - top->x) / (bot->y - top->y);
    float upper_slope = mid->y > top->y ? (mid->x - top->x) / (mid->y - top->y) : 0.0f;
    float lower_slope = bot->y > mid->y ? (bot->x - mid->x) / (bot->y - mid->y) : 0.0f;

    // ピクセルの中心 (x + 0.5, y + 0.5) が三角形の内側に入る行と列だけを処理する。
    int y0 = (int)ceilf(top->y - 0.5f), y1 = (int)ceilf(bot->y - 0.5f);
    if(y0 < 0) y0 = 0;
    if(y1 > rt->height) y1 = rt->height;
    uint32_t shaded = 0;
    for(int y = y0; y < y1; ++y) {
        float py = y + 0.5f;
        float xa = top->x + (py - top->y) * long_slope;
        float xb = py < mid->y ? top->x + (py - top->y) * upper_slope
                               : mid->x + (py - mid->y) * lower_slope;
        if(xa > xb) { float s = xa; xa = xb; xb = s; }
        int x0 = (int)ceilf(xa - 0.5f), x1 = (int)ceilf(xb - 0.5f);
        if(x0 < 0) x0 = 0;
        if(x1 > rt->width) x1 = rt->width;
        if(x0 >= x1)
            continue;

        // 行の最初のピクセルで平面の式を評価し、あとは 1 ピクセル右へ進むたびに傾きを足す。
        float dx = x0 + 0.5f - a->x, dy = py - a->y;
        float iw = a->inv_w + dwdx * dx + dwdy * dy;
        float q[N];
        for(int i = 0; i < N; ++i)
            q[i] = q0[i] + dqdx[i] * dx + dqdy[i] * dy;

        uint16_t *color = rt->color + y * rt->width;
        float *depth = rt->depth + y * rt->width;
        for(int x = x0; x < x1; ++x) {
            if(iw > depth[x]) {          // 深度テスト。隠れるピクセルではシェーダーを呼ばない
                float w = 1.0f / iw;     // 「属性 / w」に w を掛けて、属性の値に戻す
                VaryingArray in;
                for(int i = 0; i < N; ++i)
                    in.f[i] = q[i] * w;
                color[x] = pack_rgb565(shader(&in.v, u), x, y);
                depth[x] = iw;
                ++shaded;
            }
            iw += dwdx;
            for(int i = 0; i < N; ++i)
                q[i] += dqdx[i];
        }
    }
    rt->shaded += shaded;
}
