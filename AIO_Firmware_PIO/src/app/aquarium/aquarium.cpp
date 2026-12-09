#include "app/app_conf.h"

#if APP_AQUARIUM_USE

#include "aquarium_model.h"
#include "driver/screen_mirror.h"
#include "sys/app_controller.h"

#include <Preferences.h>
#include <cstdlib>
#include <esp_system.h>

extern const lv_img_dsc_t app_aquarium_icon;

namespace
{
constexpr uint32_t frame_interval_ms = 40;
constexpr uint32_t picker_timeout_ms = 9000;
constexpr uint32_t checkpoint_interval_ms = 120000;
constexpr int neutral_tilt_threshold = 2500;

constexpr int sprite_width = 15;
constexpr int sprite_height = 9;
constexpr unsigned species_count = static_cast<unsigned>(aquarium::Species::Count);
const char fish_sprites[species_count][sprite_height][sprite_width + 1] = {
    {
        "       fff     ",
        "      fbddff   ",
        "f   fbddddddf  ",
        "ff fbbddddwdff ",
        "fffbdddllldeddf",
        "ff fbbdddddddf ",
        "f   fbdddddf   ",
        "      fffff    ",
        "               ",
    },
    {
        "      ffff     ",
        "    fbbdddf    ",
        "f  fbdllllbdf  ",
        "fffbdddddddwdff",
        "fffbddldddddedf",
        "fffbddlllllddbf",
        "f  fbbbbddddbf ",
        "    fffffbbf   ",
        "      f  f     ",
    },
    {
        "       ff      ",
        "      fdf      ",
        "     fddff     ",
        "f   fbbdddf    ",
        "ff fbdldddddff ",
        "fffbdlbdldwddff",
        "ff fbdlddddedf ",
        "f   fbbdddfff  ",
        "     ff  ff    ",
    },
};

struct FishPalette
{
    uint32_t fin;
    uint32_t shadow;
    uint32_t body;
    uint32_t light;
};

const FishPalette fish_palettes[species_count] = {
    {0x197496, 0x147b8d, 0x1bbed3, 0x88f5e8},
    {0x965025, 0xad6538, 0xf0a44f, 0xffdc93},
    {0x574c9f, 0x7857aa, 0xac7ae1, 0xe5b4fa},
};

aquarium::Tank tank;
aquarium::ShakeDetector shake_detector;
lv_obj_t *viewport = nullptr;
lv_obj_t *hint = nullptr;
uint32_t started_at;
uint32_t last_frame_at;
uint32_t scene_time;
uint32_t last_save_at;
uint32_t picker_used_at;
uint32_t pending_tilt_at;
ACTIVE_TYPE pending_tilt = UNKNOWN;
aquarium::Species selected_species = aquarium::Species::NeonTetra;
bool picker_open;
bool forward_latched;
bool side_latched;

void drawBlock(lv_draw_ctx_t *ctx, lv_draw_rect_dsc_t &brush, uint32_t color,
               int x, int y, int width, int height)
{
    brush.bg_color = lv_color_hex(color);
    const lv_area_t rect = {static_cast<lv_coord_t>(x), static_cast<lv_coord_t>(y),
                            static_cast<lv_coord_t>(x + width - 1),
                            static_cast<lv_coord_t>(y + height - 1)};
    lv_draw_rect(ctx, &brush, &rect);
}

uint32_t fishColor(char pixel, const FishPalette &palette)
{
    switch (pixel)
    {
    case 'f':
        return palette.fin;
    case 'b':
        return palette.shadow;
    case 'l':
        return palette.light;
    case 'e':
        return 0x080e17;
    case 'w':
        return 0xf5fffb;
    default:
        return palette.body;
    }
}

void drawFish(lv_draw_ctx_t *ctx, lv_draw_rect_dsc_t &brush, const lv_area_t &area, unsigned index)
{
    const aquarium::Fish &fish = tank.fish[index];
    if (fish.life == aquarium::FishLife::Empty)
    {
        return;
    }
    const unsigned species_index = static_cast<unsigned>(fish.species);
    const int fish_width = fish.pixelWidth();
    const int fish_height = fish.pixelHeight();
    const bool dying = fish.life == aquarium::FishLife::Dying;
    const int bob = static_cast<int>((scene_time / 160 + index) % 3) - 1;
    const int left = area.x1 + static_cast<int>(fish.x) - fish_width / 2;
    const int top = area.y1 + static_cast<int>(fish.y) - fish_height / 2 + bob;
    brush.bg_opa = dying ? static_cast<lv_opa_t>(210 * fish.dying_seconds / aquarium::death_animation_seconds)
                         : static_cast<lv_opa_t>(LV_OPA_COVER);
    for (int row = 0; row < sprite_height; ++row)
    {
        const int shown_row = dying ? sprite_height - 1 - row : row;
        const int y = shown_row * fish_height / sprite_height;
        const int height = (shown_row + 1) * fish_height / sprite_height - y;
        if (height == 0)
        {
            continue;
        }
        const char *pixels = fish_sprites[species_index][row];
        for (int col = 0; col < sprite_width;)
        {
            const char pixel = pixels[col];
            int end = col + 1;
            while (end < sprite_width && pixels[end] == pixel)
            {
                ++end;
            }
            if (pixel != ' ')
            {
                const int shown_col = fish.faces_right ? col : sprite_width - end;
                const int x = shown_col * fish_width / sprite_width;
                const int width = (shown_col + end - col) * fish_width / sprite_width - x;
                if (width > 0)
                {
                    drawBlock(ctx, brush, fishColor(pixel, fish_palettes[species_index]),
                              left + x, top + y, width, height);
                }
            }
            col = end;
        }
    }
}

void drawSeaweed(lv_draw_ctx_t *ctx, lv_draw_rect_dsc_t &brush, const lv_area_t &area)
{
    struct Frond
    {
        int x;
        int segments;
        int lean;
    };
    const Frond fronds[] = {
        {15, 12, -8}, {19, 18, 1}, {23, 13, 10},
        {41, 9, -6}, {45, 14, 7},
        {aquarium::width - 45, 10, -9}, {aquarium::width - 40, 15, 3},
        {aquarium::width - 24, 14, -9}, {aquarium::width - 20, 20, -1},
        {aquarium::width - 15, 13, 7},
    };
    for (unsigned index = 0; index < sizeof(fronds) / sizeof(fronds[0]); ++index)
    {
        const Frond &frond = fronds[index];
        const int cycle = static_cast<int>((scene_time / 145 + index * 3) % 16);
        const int sway = cycle < 8 ? cycle - 4 : 12 - cycle;
        for (int step = 0; step < frond.segments; ++step)
        {
            const int bend = frond.lean * step / frond.segments +
                             sway * step * step / (frond.segments * frond.segments);
            const int x = area.x1 + frond.x + bend;
            const int y = area.y2 - 6 - step * 4;
            const uint32_t color = step < frond.segments / 2 ? 0x185c47 : 0x279771;
            drawBlock(ctx, brush, color, x, y, 3, 5);
            if (step % 2 != 0)
            {
                const bool left = (step / 2 + index) % 2 == 0;
                drawBlock(ctx, brush, 0x217959, x + (left ? -4 : 3), y - 2, 4, 3);
            }
        }
    }
}

void drawTank(lv_event_t *event)
{
    lv_area_t area;
    lv_obj_get_coords(lv_event_get_target(event), &area);
    lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(event);
    lv_draw_rect_dsc_t brush;
    lv_draw_rect_dsc_init(&brush);
    brush.bg_opa = LV_OPA_COVER;

    drawSeaweed(ctx, brush, area);
    for (unsigned index = 0; index < 7; ++index)
    {
        const int x = area.x1 + 13 + (index * 53) % (aquarium::width - 26);
        const int y = area.y2 - ((scene_time / (53 + index * 8) + index * 33) % (aquarium::height - 3)) - 2;
        const int size = index % 3 == 0 ? 3 : 2;
        drawBlock(ctx, brush, 0x204956, x, y, size, size);
    }

    for (const aquarium::Food &pellet : tank.food)
    {
        if (pellet.remaining_seconds > 0.0f)
        {
            drawBlock(ctx, brush, 0xffd576,
                      area.x1 + static_cast<int>(pellet.x), area.y1 + static_cast<int>(pellet.y), 3, 3);
        }
    }

    for (unsigned index = 0; index < aquarium::fish_capacity; ++index)
    {
        drawFish(ctx, brush, area, index);
    }
}

void loadTank(uint32_t seed)
{
    aquarium::Tank::Save stored = {};
    Preferences storage;
    bool loaded = false;
    if (storage.begin("aquarium", true))
    {
        const auto stored_size = storage.getBytes("fish", &stored, sizeof(stored));
        loaded = tank.restore(stored, seed, stored_size);
        storage.end();
    }
    if (!loaded)
    {
        tank.reset(seed);
    }
}

void saveTank(uint32_t now)
{
    last_save_at = now;
    Preferences storage;
    if (storage.begin("aquarium", false))
    {
        const aquarium::Tank::Save saved = tank.snapshot();
        storage.putBytes("fish", &saved, sizeof(saved));
        storage.end();
    }
}

void refreshHint()
{
    if (!picker_open)
    {
        lv_obj_add_flag(hint, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    const unsigned count = tank.population();
    lv_label_set_text_fmt(hint, "%s  %u/%u%s\nLEFT/RIGHT   FORWARD: ADD",
                          aquarium::speciesInfo(selected_species).name,
                          count, aquarium::fish_capacity,
                          count == aquarium::fish_capacity ? " FULL" : "");
    lv_obj_clear_flag(hint, LV_OBJ_FLAG_HIDDEN);
}

void updatePicker(ACTIVE_TYPE action, uint32_t now)
{
    const bool forward = picker_open && action == UP && !forward_latched;
    const bool sideways = !side_latched && (action == TURN_LEFT || (picker_open && action == TURN_RIGHT));
    if (!forward && !sideways)
    {
        return;
    }

    // Two consecutive IMU action samples keep feed shakes from selecting fish.
    if (pending_tilt != action || now - pending_tilt_at > 320)
    {
        pending_tilt = action;
        pending_tilt_at = now;
        return;
    }

    pending_tilt = UNKNOWN;
    picker_used_at = now;
    if (forward)
    {
        forward_latched = true;
        if (tank.addFish(selected_species))
        {
            saveTank(now);
        }
    }
    else
    {
        side_latched = true;
        if (picker_open)
        {
            const unsigned step = action == TURN_RIGHT ? 1 : species_count - 1;
            selected_species = static_cast<aquarium::Species>(
                (static_cast<unsigned>(selected_species) + step) % species_count);
        }
        picker_open = true;
    }
    refreshHint();
}

int aquariumInit(AppController *)
{
    loadTank(esp_random());
    shake_detector = {};
    started_at = last_frame_at = last_save_at = millis();
    scene_time = 0;
    pending_tilt = UNKNOWN;
    selected_species = aquarium::Species::NeonTetra;
    picker_open = forward_latched = side_latched = false;

    lv_obj_t *page = lv_obj_create(nullptr);
    screen_mirror_set_aquarium(page);
    lv_obj_set_style_bg_color(page, lv_color_black(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(page, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(page, [](lv_event_t *event) {
        lv_obj_del_async(lv_event_get_target(event));
    }, LV_EVENT_SCREEN_UNLOADED, nullptr);

    viewport = lv_obj_create(page);
    lv_obj_remove_style_all(viewport);
    lv_obj_clear_flag(viewport, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(viewport, aquarium::width, aquarium::height);
    lv_obj_align(viewport, LV_ALIGN_CENTER, 0, 0);
    lv_obj_add_event_cb(viewport, drawTank, LV_EVENT_DRAW_MAIN, nullptr);

    hint = lv_label_create(page);
    lv_obj_set_style_text_color(hint, lv_color_hex(0x76a7a9), LV_PART_MAIN);
    lv_obj_set_style_text_align(hint, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -8);
    refreshHint();
    lv_scr_load(page);
    return 0;
}

void aquariumProcess(AppController *sys, const ImuAction *action)
{
    if (action->active == RETURN)
    {
        sys->app_exit();
        return;
    }

    const uint32_t now = millis();
    const uint32_t elapsed = now - last_frame_at;
    if (elapsed >= frame_interval_ms)
    {
        last_frame_at = now;
        scene_time = now - started_at;
        const bool population_changed = tank.update(elapsed / 1000.0f);
        if (population_changed || now - last_save_at >= checkpoint_interval_ms)
        {
            saveTank(now);
        }

        // The first setup pass can run before the MPU6050 has initialized.
        if (scene_time >= 500)
        {
            ImuAction motion = {};
            mpu.getVirtureMotion6(&motion);
            if (std::abs(motion.v_ax) <= neutral_tilt_threshold)
            {
                forward_latched = false;
                if (pending_tilt == UP)
                {
                    pending_tilt = UNKNOWN;
                }
            }
            if (std::abs(motion.v_ay) <= neutral_tilt_threshold)
            {
                side_latched = false;
                if (pending_tilt == TURN_LEFT || pending_tilt == TURN_RIGHT)
                {
                    pending_tilt = UNKNOWN;
                }
            }
            if (shake_detector.sample(motion.v_ax, motion.v_ay, motion.v_az, now) && tank.feed())
            {
                rgb_flash(0, 245, 200);
            }
        }
        const bool picker_expired = picker_open && now - picker_used_at >= picker_timeout_ms;
        if (picker_expired)
        {
            picker_open = false;
        }
        if (picker_expired || (picker_open && population_changed))
        {
            refreshHint();
        }
        lv_obj_invalidate(viewport);
    }

    updatePicker(action->active, now);
    vTaskDelay(pdMS_TO_TICKS(5));
}

int aquariumExit(void *)
{
    saveTank(millis());
    viewport = nullptr;
    hint = nullptr;
    return 0;
}
}

// A sustained back tilt exits so a quick shake can be used for feeding.
APP_OBJ aquarium_app = {"Aquarium", &app_aquarium_icon, "", aquariumInit, aquariumProcess,
                        nullptr, aquariumExit, nullptr, true};

#endif
