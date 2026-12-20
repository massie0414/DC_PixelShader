#ifndef HUD_H
#define HUD_H

#include <stdbool.h>
#include <stdint.h>
#include "pixel_shader.h"

bool hud_init(void);
void hud_draw(const Uniforms *u, bool paused, float fps, uint32_t shaded);
void hud_shutdown(void);

#endif
