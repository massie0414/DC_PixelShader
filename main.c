#include <kos.h>
#include "scene.h"
#include "hud.h"

KOS_INIT_FLAGS(INIT_DEFAULT);

// SH-4 が描く 320 × 240 の画面。ストアキューでテクスチャへ送るため 32 バイト境界に置く。
static uint16_t color_buffer[SCREEN_W * SCREEN_H] __attribute__((aligned(32)));
static float depth_buffer[SCREEN_W * SCREEN_H];

static pvr_ptr_t frame_texture;
static pvr_poly_hdr_t frame_header;

static bool init_frame_texture(void) {
    frame_texture = pvr_mem_malloc(sizeof(color_buffer));
    if(!frame_texture)
        return false;

    // 幅 320 は 2 のべき乗ではないので、ストライド指定のテクスチャにする。
    // サイズには 2 のべき乗に切り上げた 512 × 256 を渡し、1 行の幅は pvr_txr_set_stride() で伝える。
    pvr_poly_cxt_t ctx;
    pvr_poly_cxt_txr(&ctx, PVR_LIST_OP_POLY,
                     PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED | PVR_TXRFMT_X32_STRIDE,
                     512, 256, frame_texture, PVR_FILTER_NEAREST);
    ctx.gen.culling = PVR_CULLING_NONE;
    ctx.txr.env = PVR_TXRENV_REPLACE;   // 頂点色を掛けず、シェーダーが出した色をそのまま表示
    pvr_poly_compile(&frame_header, &ctx);
    pvr_txr_set_stride(SCREEN_W);
    return true;
}

// テクスチャを画面全体に 2 倍で貼る。HUD より奥になるよう z (= 1/w) は小さくする。
static void draw_frame(void) {
    const float u1 = SCREEN_W / 512.0f, v1 = SCREEN_H / 256.0f;
    pvr_vertex_t q[] = {
        { .flags=PVR_CMD_VERTEX,     .x=0,   .y=0,   .z=0.01f, .u=0,  .v=0,  .argb=0xffffffff },
        { .flags=PVR_CMD_VERTEX,     .x=640, .y=0,   .z=0.01f, .u=u1, .v=0,  .argb=0xffffffff },
        { .flags=PVR_CMD_VERTEX,     .x=0,   .y=480, .z=0.01f, .u=0,  .v=v1, .argb=0xffffffff },
        { .flags=PVR_CMD_VERTEX_EOL, .x=640, .y=480, .z=0.01f, .u=u1, .v=v1, .argb=0xffffffff }
    };
    pvr_prim(&frame_header, sizeof(frame_header));
    pvr_prim(q, sizeof(q));
}

static uint32_t pressed_buttons(void) {
    static uint32_t previous;
    maple_device_t *pad = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
    const cont_state_t *state = pad ? maple_dev_status(pad) : NULL;
    uint32_t buttons = state ? state->buttons : 0;
    uint32_t pressed = buttons & ~previous;
    previous = buttons;
    return pressed;
}

int main(void) {
    vid_set_mode(DM_640x480, PM_RGB565);
    if(pvr_init_defaults() < 0)
        return 1;
    scene_init();
    if(!init_frame_texture() || !hud_init()) {
        printf("PVR texture allocation failed\n");
        pvr_shutdown();
        return 1;
    }

    RenderTarget target = { color_buffer, depth_buffer, SCREEN_W, SCREEN_H, 0 };
    Uniforms uniforms = { .mode = MODE_PER_PIXEL, .texture = true, .diffuse = true, .specular = true };
    bool paused = false;
    float time = 0.0f, fps = 0.0f;
    int frames = 0;
    uint64_t previous = timer_ms_gettime64(), fps_start = previous;

    for(;;) {
        uint32_t pressed = pressed_buttons();
        if(pressed & CONT_START) break;
        if(pressed & CONT_A) uniforms.texture = !uniforms.texture;
        if(pressed & CONT_B) uniforms.diffuse = !uniforms.diffuse;
        if(pressed & CONT_X) uniforms.specular = !uniforms.specular;
        if(pressed & CONT_Y) paused = !paused;
        if(pressed & CONT_DPAD_RIGHT)
            uniforms.mode = (ShadeMode)((uniforms.mode + 1) % MODE_COUNT);
        if(pressed & CONT_DPAD_LEFT)
            uniforms.mode = (ShadeMode)((uniforms.mode + MODE_COUNT - 1) % MODE_COUNT);

        uint64_t now = timer_ms_gettime64();
        if(!paused)
            time += (float)(now - previous) * 0.001f;
        previous = now;
        ++frames;
        if(now - fps_start >= 1000) {
            fps = frames * 1000.0f / (float)(now - fps_start);
            frames = 0;
            fps_start = now;
        }

        // 1. SH-4 で 1 フレームを描く。頂点シェーダー → 補間 → ピクセルシェーダー。
        scene_render(&target, &uniforms, time);

        // 2. PVR が前のフレームを描き終えてから、表示用のテクスチャを書き換える。
        pvr_wait_ready();
        pvr_wait_render_done();
        pvr_txr_load(color_buffer, frame_texture, sizeof(color_buffer));

        // 3. 画面全体の四角形として表示し、その上に操作説明を重ねる。
        pvr_scene_begin();
        pvr_list_begin(PVR_LIST_OP_POLY);
        draw_frame();
        pvr_list_finish();
        pvr_list_begin(PVR_LIST_TR_POLY);
        hud_draw(&uniforms, paused, fps, target.shaded);
        pvr_list_finish();
        pvr_scene_finish();
    }

    pvr_wait_ready();
    pvr_wait_render_done();
    hud_shutdown();
    pvr_mem_free(frame_texture);
    pvr_shutdown();
    return 0;
}
