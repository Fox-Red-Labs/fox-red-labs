#ifndef SCENE_H
#define SCENE_H
#include "lvgl.h"
#define FB_W 240
#define FB_H 135
/* Builds the fixed test scene on the active screen. Same file on the board and on the Mac. */
void scene_build(void);
#endif
