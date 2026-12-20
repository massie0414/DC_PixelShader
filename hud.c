// 操作説明と計測値の表示。PVR の半透明ポリゴンで、SH-4 が描いた画面の上に重ねる。
#include <kos.h>
#include <stdio.h>
#include <string.h>
#include "hud.h"

static pvr_ptr_t atlas;
static pvr_poly_hdr_t letters;

static const char *const MODE_NAMES[MODE_COUNT] = { "PER PIXEL", "PER VERTEX", "UV", "NORMAL" };

// 5 × 7 の自作フォント。1 バイトが縦 1 列、下位ビットが上。
static const uint8_t font[128][5] = {
    ['A']={126,9,9,9,126}, ['B']={127,73,73,73,54}, ['C']={62,65,65,65,34},
    ['D']={127,65,65,34,28}, ['E']={127,73,73,73,65}, ['F']={127,9,9,9,1},
    ['H']={127,8,8,8,127}, ['I']={65,65,127,65,65}, ['L']={127,64,64,64,64},
    ['M']={127,2,12,2,127}, ['N']={127,4,8,16,127}, ['O']={62,65,65,65,62},
    ['P']={127,9,9,9,6}, ['R']={127,9,25,41,70}, ['S']={38,73,73,73,50},
    ['T']={1,1,127,1,1}, ['U']={63,64,64,64,63}, ['V']={31,32,64,32,31},
    ['X']={99,20,8,20,99}, ['Y']={3,4,120,4,3},
    ['0']={62,81,73,69,62}, ['1']={0,66,127,64,0}, ['2']={98,81,73,73,70},
    ['3']={34,65,73,73,54}, ['4']={24,20,18,127,16}, ['5']={39,69,69,69,57},
    ['6']={60,74,73,73,48}, ['7']={1,113,9,5,3}, ['8']={54,73,73,73,54},
    ['9']={6,73,73,41,30}, ['.']={0,96,96,0,0}, ['<']={8,20,34,65,0},
    ['>']={0,65,34,20,8}, ['/']={96,120,30,7,1}
};

bool hud_init(void) {
    static uint16_t pixels[64][128] __attribute__((aligned(32)));
    atlas = pvr_mem_malloc(sizeof(pixels));
    if(!atlas)
        return false;
    for(int c = 0; c < 128; ++c) {
        for(int y = 0; y < 8; ++y) {
            for(int x = 0; x < 8; ++x) {
                bool lit = x < 5 && (font[c][x] & (1 << y));
                if(c == '#')  // ボタンの枠
                    lit = (x > 0 && x < 7) || (y > 0 && y < 7);
                if(c == '=')  // 帯と罫線
                    lit = true;
                pixels[c / 16 * 8 + y][c % 16 * 8 + x] = lit ? 0xffff : 0;
            }
        }
    }
    pvr_txr_load(pixels, atlas, sizeof(pixels));
    pvr_poly_cxt_t ctx;
    pvr_poly_cxt_txr(&ctx, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_NONTWIDDLED,
                     128, 64, atlas, PVR_FILTER_NONE);
    ctx.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&letters, &ctx);
    return true;
}

static void quad(int c, float x, float y, float w, float h, float z,
                 uint32_t top, uint32_t bottom) {
    float u = (c % 16) / 16.0f, v = (c / 16) / 8.0f;
    float du = 1.0f / 16.0f, dv = 1.0f / 8.0f;
    pvr_vertex_t q[] = {
        { .flags=PVR_CMD_VERTEX,     .x=x,   .y=y,   .z=z, .u=u,    .v=v,    .argb=top },
        { .flags=PVR_CMD_VERTEX,     .x=x+w, .y=y,   .z=z, .u=u+du, .v=v,    .argb=top },
        { .flags=PVR_CMD_VERTEX,     .x=x,   .y=y+h, .z=z, .u=u,    .v=v+dv, .argb=bottom },
        { .flags=PVR_CMD_VERTEX_EOL, .x=x+w, .y=y+h, .z=z, .u=u+du, .v=v+dv, .argb=bottom }
    };
    pvr_prim(q, sizeof(q));
}

static void text(float x, float y, int scale, uint32_t color, const char *s) {
    for(; *s; ++s, x += scale * 6)
        if(*s != ' ')
            quad(*s, x, y, scale * 8, scale * 8, 3.0f, color, color);
}

static void text_right(float right, float y, int scale, uint32_t color, const char *s) {
    text(right - (float)(strlen(s) * 6 - 1) * scale, y, scale, color, s);
}

static void key(float x, float y, const char *button, const char *label, uint32_t color, bool on) {
    float w = 12.0f * strlen(button) + 12.0f;
    if(!on)
        color = 0xff526980;
    quad('#', x, y, w, 24, 2.0f, color, color);
    text(x + 7, y + 5, 2, 0xff081224, button);
    text(x + w + 8, y + 5, 2, on ? 0xffecf6ff : 0xff7a90a8, label);
}

void hud_draw(const Uniforms *u, bool paused, float fps, uint32_t shaded) {
    char line[24];
    bool lit = u->mode == MODE_PER_PIXEL || u->mode == MODE_PER_VERTEX;

    pvr_prim(&letters, sizeof(letters));
    quad('=', 0, 0,   640, 64, 1.0f, 0xd0060b18, 0x98060b18);
    quad('=', 0, 404, 640, 76, 1.0f, 0x98060b18, 0xd0060b18);
    quad('=', 0, 64,  640, 2,  1.0f, 0xff304360, 0xff304360);
    quad('=', 0, 402, 640, 2,  1.0f, 0xff304360, 0xff304360);

    text(32, 20, 3, 0xffff8560, "/");
    text(44, 20, 3, 0xffffca52, "/");
    text(56, 20, 3, 0xff48bfff, "/");
    text(84, 20, 3, 0xffeff8ff, "PIXEL SHADER");

    int tenths = (int)(fps * 10.0f + 0.5f);
    snprintf(line, sizeof(line), "FPS %d.%d", tenths / 10, tenths % 10);
    text_right(608, 14, 2, 0xff98b7d2, line);
    snprintf(line, sizeof(line), "SHADED %u", (unsigned)shaded);   // ピクセルシェーダーの実行回数
    text_right(608, 36, 2, 0xff98b7d2, line);

    key(32, 412, "<>", MODE_NAMES[u->mode], 0xffb48cff, true);
    text(488, 417, 2, 0xff97aec7, "START EXIT");
    // UV と NORMAL の表示ではテクスチャと照明を使わないので、A・B・X を暗くする。
    key(32,  444, "A", "TEXTURE",  0xffff725b, lit && u->texture);
    key(168, 444, "B", "DIFFUSE",  0xffffca52, lit && u->diffuse);
    key(304, 444, "X", "SPECULAR", 0xff48bfff, lit && u->specular);
    key(452, 444, "Y", paused ? "PLAY" : "PAUSE", 0xff53edd1, true);
}

void hud_shutdown(void) {
    pvr_mem_free(atlas);
}
