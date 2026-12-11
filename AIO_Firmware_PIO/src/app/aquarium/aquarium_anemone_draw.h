#ifndef AQUARIUM_ANEMONE_DRAW_H
#define AQUARIUM_ANEMONE_DRAW_H

#include "aquarium_model.h"
#include "lvgl.h"

#include <algorithm>

namespace aquarium
{
inline void drawAnemone(lv_draw_ctx_t *ctx, const lv_area_t &area, uint32_t time,
                        float feed_seconds, bool foreground)
{
    const int x = area.x1 + anemone_x;
    const int y = area.y1 + anemone_y;
    const lv_area_t bounds{static_cast<lv_coord_t>(x - 30), static_cast<lv_coord_t>(y - 29),
                           static_cast<lv_coord_t>(x + 29), static_cast<lv_coord_t>(y + 20)};
    if (!_lv_area_is_on(&bounds, ctx->clip_area))
    {
        return;
    }
    lv_draw_rect_dsc_t rounded;
    lv_draw_rect_dsc_init(&rounded);
    rounded.radius = LV_RADIUS_CIRCLE;
    const auto fill = [&](int left, int top, int w, int h, uint32_t color, lv_opa_t opacity = LV_OPA_COVER) {
        const lv_area_t rect{static_cast<lv_coord_t>(x + left), static_cast<lv_coord_t>(y + top),
                             static_cast<lv_coord_t>(x + left + w - 1), static_cast<lv_coord_t>(y + top + h - 1)};
        rounded.bg_color = lv_color_hex(color);
        rounded.bg_opa = opacity;
        lv_draw_rect(ctx, &rounded, &rect);
    };
    if (!foreground)
    {
        fill(-20, 14, 44, 7, 0x051022, LV_OPA_80);
        fill(-11, 7, 25, 12, 0x452238);
        fill(-9, 7, 18, 10, 0x713851);
        fill(-7, 8, 5, 7, 0x995568);
        fill(-17, 0, 36, 12, 0x622d50);
        fill(-15, 0, 33, 7, 0xac5a7b);
        fill(-11, 1, 25, 6, 0x47365d);
        fill(-7, 3, 16, 3, 0x845675);
        const float travel = (anemone_feed_duration_seconds - feed_seconds) * 2.8f;
        if (feed_seconds > 0.0f && travel < 1.0f)
        {
            const int pellet_y = -7 + static_cast<int>(travel * 9.0f);
            fill(-1, pellet_y, 3, 3, 0xe6a25f);
            fill(-1, pellet_y, 1, 1, 0xffdf97);
        }
    }
    else
    {
        fill(-16, 5, 34, 10, 0x4a2448);
        fill(-15, 3, 32, 9, 0x8a426a);
        fill(-12, 4, 18, 3, 0xb66990);
    }

    struct Tentacle
    {
        int8_t root_x, root_y, tip_x, tip_y, bend;
        uint8_t bulb;
    };
    // The tentacles on the far side leave an opening for the fish between the two layers.
    static constexpr Tentacle tendrils[] = {
        {-15, 2, -24, -9, -5, 5}, {-12, 0, -19,-16,-6,5}, {-8,-1,-13,-20,-4,5},
        {-4,-2,-5,-23,-2,6}, {0,-2,3,-22,5,5}, {4,-1,9,-21,4,6},
        {8,0,16,-18,6,5}, {12,0,21,-12,6,5}, {15,3,24,-6,5,5},
        {-15,6,-24,1,-5,6}, {-11,8,-18,-4,-5,6}, {-8,10,-9,1,-4,6},
        {-3,11,-5,4,-4,6}, {1,11,5,1,4,6}, {6,11,11,2,4,6},
        {10,9,16,-3,5,7}, {14,7,23,1,5,6},
    };
    constexpr unsigned rear_count = 9;
    const unsigned begin = foreground ? rear_count : 0;
    const unsigned end = foreground ? sizeof(tendrils) / sizeof(tendrils[0]) : rear_count;
    const int tide = (time % 3610U) * 360U / 3610U;
    const int curl = feed_seconds > 0.0f ? static_cast<int>(std::min(3.0f, feed_seconds * 2.0f)) : 0;
    lv_draw_line_dsc_t stroke;
    lv_draw_line_dsc_init(&stroke);
    stroke.round_start = stroke.round_end = 1;

    for (unsigned index = begin; index < end; ++index)
    {
        const auto &arm = tendrils[index];
        const int drift = lv_trigo_sin(tide + index * 23) * (foreground ? 3 : 4) / LV_TRIGO_SIN_MAX;
        const int lift = lv_trigo_sin(tide + 75 + index * 11) * 2 / LV_TRIGO_SIN_MAX;
        const int tx = arm.tip_x + drift;
        const int ty = arm.tip_y + lift + curl;
        const lv_point_t root{static_cast<lv_coord_t>(x + arm.root_x), static_cast<lv_coord_t>(y + arm.root_y)};
        const lv_point_t middle{static_cast<lv_coord_t>(x + (arm.root_x + tx) / 2 + arm.bend),
                                static_cast<lv_coord_t>(y + (arm.root_y + ty) / 2 + 2)};
        const lv_point_t tip{static_cast<lv_coord_t>(x + tx), static_cast<lv_coord_t>(y + ty)};
        stroke.width = foreground ? 5 : 4;
        stroke.color = lv_color_hex(foreground ? 0xa05e8b : 0x65496e);
        lv_draw_line(ctx, &stroke, &root, &middle);
        stroke.width = foreground ? 4 : 3;
        stroke.color = lv_color_hex(foreground ? 0xc28aac : 0x8e7e9d);
        lv_draw_line(ctx, &stroke, &middle, &tip);
        const int diameter = arm.bulb;
        const int left = tx - diameter / 2;
        const int top = ty - diameter / 2;
        fill(left, top, diameter, diameter, foreground ? 0x3a8a81 : 0x2a605e);
        fill(left, top, diameter - 1, diameter - 1, foreground ? 0x89e8aa : 0x5aab8c);
        fill(left + 1, top, diameter / 2, diameter / 2, foreground ? 0xc6ffd1 : 0x9cdab7);
    }
}
}

#endif
