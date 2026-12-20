#ifndef SCENE_H
#define SCENE_H

#include "raster.h"

// SH-4 が描く画面の大きさ。PVR で 2 倍に拡大して 640 × 480 に表示する。
enum { SCREEN_W = 320, SCREEN_H = 240 };

void scene_init(void);
// rt は SCREEN_W × SCREEN_H。time は秒。光源とカメラの位置を u に書き込んでから描く。
void scene_render(RenderTarget *rt, Uniforms *u, float time);

#endif
