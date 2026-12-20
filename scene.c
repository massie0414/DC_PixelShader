// トーラスの頂点データ、頂点シェーダー、三角形の送り出しを担当する。KOS には依存しない。
#include <string.h>
#include "scene.h"

enum {
    SEG_U = 32,   // 輪に沿った分割数
    SEG_V = 16,   // 断面の円の分割数
    NUM_VERTS = (SEG_U + 1) * (SEG_V + 1),
    NUM_TRIS = SEG_U * SEG_V * 2
};

static const float RING_RADIUS = 1.0f;    // 輪の中心線の半径
static const float TUBE_RADIUS = 0.42f;   // 断面の半径
static const Vec3 CENTER = { 0.0f, 0.2f, 0.0f };   // トーラスの中心。画面の上下の帯を避けて少し上に置く
static const float CAMERA_Z = 4.0f;       // カメラは (0, 0, CAMERA_Z) から -Z 方向を見る
static const float FOCAL = 240.0f;        // 焦点距離 (ピクセル)。垂直画角は約 53°

typedef struct { Vec3 position, normal; float u, v; } MeshVertex;
typedef struct { Vec3 x, y, z; } Mat3;    // 3 行の回転行列

static MeshVertex mesh[NUM_VERTS];
static uint16_t triangles[NUM_TRIS][3];
static RasterVertex screen[NUM_VERTS];
static uint16_t background[SCREEN_W * SCREEN_H];

static Mat3 rotate_x(float a) {
    float c = cosf(a), s = sinf(a);
    return (Mat3){ { 1, 0, 0 }, { 0, c, -s }, { 0, s, c } };
}

static Mat3 rotate_y(float a) {
    float c = cosf(a), s = sinf(a);
    return (Mat3){ { c, 0, s }, { 0, 1, 0 }, { -s, 0, c } };
}

static Mat3 rotate_z(float a) {
    float c = cosf(a), s = sinf(a);
    return (Mat3){ { c, -s, 0 }, { s, c, 0 }, { 0, 0, 1 } };
}

static Vec3 mat3_apply(const Mat3 *m, Vec3 v) {
    return vec3(v3_dot(m->x, v), v3_dot(m->y, v), v3_dot(m->z, v));
}

static Mat3 mat3_mul(const Mat3 *a, const Mat3 *b) {
    Mat3 t = { { b->x.x, b->y.x, b->z.x }, { b->x.y, b->y.y, b->z.y }, { b->x.z, b->y.z, b->z.z } };
    return (Mat3){ mat3_apply(&t, a->x), mat3_apply(&t, a->y), mat3_apply(&t, a->z) };
}

void scene_init(void) {
    shader_init();

    // 輪に沿った角度 s と断面の角度 t から、位置・法線・UV を作る。
    const float two_pi = 6.2831853f;
    for(int j = 0; j <= SEG_V; ++j) {
        for(int i = 0; i <= SEG_U; ++i) {
            float s = (float)i / SEG_U, t = (float)j / SEG_V;
            float cs = cosf(two_pi * s), ss = sinf(two_pi * s);
            float ct = cosf(two_pi * t), st = sinf(two_pi * t);
            float ring = RING_RADIUS + TUBE_RADIUS * ct;
            mesh[j * (SEG_U + 1) + i] = (MeshVertex){
                .position = { ring * cs, TUBE_RADIUS * st, ring * ss },
                .normal   = { ct * cs, st, ct * ss },
                .u = 8.0f * s, .v = 2.0f * t      // テクスチャを輪に沿って 8 回、断面で 2 回繰り返す
            };
        }
    }

    // 外から見て反時計回りになる順に頂点を並べる。ラスタライザはこの向きで裏面を判定する。
    int k = 0;
    for(int j = 0; j < SEG_V; ++j) {
        for(int i = 0; i < SEG_U; ++i) {
            uint16_t v00 = j * (SEG_U + 1) + i, v10 = v00 + 1;
            uint16_t v01 = v00 + SEG_U + 1, v11 = v01 + 1;
            triangles[k][0] = v00; triangles[k][1] = v01; triangles[k][2] = v11; ++k;
            triangles[k][0] = v00; triangles[k][1] = v11; triangles[k][2] = v10; ++k;
        }
    }

    // 背景は上下が暗い紺色のグラデーション。毎フレーム、カラーバッファの初期値として写す。
    for(int y = 0; y < SCREEN_H; ++y) {
        float t = fabsf((y + 0.5f) * (2.0f / SCREEN_H) - 1.0f);
        Color c = { 0.098f - 0.071f * t, 0.169f - 0.122f * t, 0.275f - 0.165f * t };
        for(int x = 0; x < SCREEN_W; ++x)
            background[y * SCREEN_W + x] = pack_rgb565(c, x, y);
    }
}

// 頂点シェーダー。1 頂点につき 1 回呼ぶ。
// 位置を画面へ投影し、ピクセルシェーダーへ渡す属性をそろえる。
static void vertex_shader(const MeshVertex *in, const Mat3 *model, const Uniforms *u,
                          RasterVertex *out) {
    Vec3 p = v3_add(mat3_apply(model, in->position), CENTER);   // モデル空間からワールド空間へ
    Vec3 n = mat3_apply(model, in->normal);     // 回転だけなので、法線も同じ行列で回す

    // 透視投影。カメラからの奥行き w で割る。このモデルは常にカメラの前 (w > 0) にある。
    float w = CAMERA_Z - p.z;
    out->inv_w = 1.0f / w;
    out->x = SCREEN_W * 0.5f + FOCAL * p.x * out->inv_w;
    out->y = SCREEN_H * 0.5f - FOCAL * p.y * out->inv_w;

    out->var.u = in->u;
    out->var.v = in->v;
    out->var.normal = n;
    out->var.position = p;

    // PER VERTEX では照明をここで計算し、ラスタライザには結果の明るさだけを補間させる。
    Lighting lit = { 0.0f, 0.0f };
    if(u->mode == MODE_PER_VERTEX)
        lit = light_point(n, p, u);
    out->var.diffuse = lit.diffuse;
    out->var.specular = lit.specular;
}

// 光源の位置に光る点を描く。深度テストをするので、トーラスの陰では隠れる。
static void draw_light(RenderTarget *rt, Vec3 light) {
    float inv_w = 1.0f / (CAMERA_Z - light.z);
    float cx = SCREEN_W * 0.5f + FOCAL * light.x * inv_w;
    float cy = SCREEN_H * 0.5f - FOCAL * light.y * inv_w;
    float r = 0.06f * FOCAL * inv_w;
    int x0 = (int)(cx - r), x1 = (int)(cx + r) + 1;
    int y0 = (int)(cy - r), y1 = (int)(cy + r) + 1;
    for(int y = y0 < 0 ? 0 : y0; y <= y1 && y < SCREEN_H; ++y) {
        for(int x = x0 < 0 ? 0 : x0; x <= x1 && x < SCREEN_W; ++x) {
            float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
            float k = 1.0f - (dx * dx + dy * dy) / (r * r);   // 中心で 1、縁で 0
            int i = y * SCREEN_W + x;
            if(k <= 0.0f || inv_w <= rt->depth[i])
                continue;
            rt->color[i] = pack_rgb565((Color){ 1.0f, 0.86f + 0.14f * k, 0.45f + 0.55f * k }, x, y);
        }
    }
}

void scene_render(RenderTarget *rt, Uniforms *u, float time) {
    // uniform の更新。1 フレームの間はすべての頂点とピクセルで同じ値を使う。
    Mat3 roll = rotate_z(0.25f * sinf(0.23f * time));
    Mat3 tilt = rotate_x(0.80f + 0.20f * sinf(0.31f * time));
    Mat3 spin = rotate_y(0.50f * time);
    Mat3 model = mat3_mul(&roll, &tilt);
    model = mat3_mul(&model, &spin);
    float a = 0.8f * time;
    u->light = v3_add(CENTER, vec3(1.3f * cosf(a), 0.6f * sinf(a), 1.7f));   // トーラスの手前を回る
    u->eye = vec3(0.0f, 0.0f, CAMERA_Z);

    for(int i = 0; i < NUM_VERTS; ++i)
        vertex_shader(&mesh[i], &model, u, &screen[i]);

    memcpy(rt->color, background, sizeof(background));
    memset(rt->depth, 0, sizeof(float) * SCREEN_W * SCREEN_H);   // 1/w = 0 は無限に遠い
    rt->shaded = 0;

    for(int i = 0; i < NUM_TRIS; ++i)
        raster_triangle(rt, &screen[triangles[i][0]], &screen[triangles[i][1]],
                        &screen[triangles[i][2]], pixel_shader, u);

    draw_light(rt, u->light);
}
