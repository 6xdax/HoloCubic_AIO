#ifndef SCREEN_MIRROR_H
#define SCREEN_MIRROR_H

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

void screen_mirror_set_menu(lv_obj_t *screen);
void screen_mirror_set_aquarium(lv_obj_t *screen);

#ifdef __cplusplus
}

bool screen_mirror_screen_is_supported();
void screen_mirror_start();
void screen_mirror_capture_if_requested();
void screen_mirror_copy_pixels(const lv_area_t *area, const lv_color_t *colors);
#endif

#endif
