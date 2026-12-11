#include "aquarium.h"
#include "app/app_conf.h"

#if APP_AQUARIUM_USE

#include "aquarium_model.h"
#include "aquarium_anemone_draw.h"
#include "aquarium_bottom_draw.h"
#include "aquarium_fish_draw.h"
#include "realistic_scene.h"
#include "driver/screen_mirror.h"
#include "driver/usb_theme_upload.h"
#include "sys/app_controller.h"

#include <Preferences.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <esp_system.h>

extern "C"
{
extern const lv_img_dsc_t app_aquarium_icon;
extern const lv_img_dsc_t app_realistic_aquarium_icon;
extern const lv_img_dsc_t aquarium_reef;
extern const lv_img_dsc_t aquarium_foreground_rocks;
LV_FONT_DECLARE(aquarium_picker_font);
}

namespace
{
constexpr uint32_t frame_interval_ms = 33;
constexpr uint32_t picker_timeout_ms = 9000;
constexpr uint32_t picker_confirm_ms = 100;
constexpr uint32_t picker_repeat_delay_ms = 800;
constexpr uint32_t picker_repeat_ms = 650;
constexpr uint32_t checkpoint_interval_ms = 120000;
constexpr int neutral_tilt_threshold = 2500;
constexpr uint32_t reset_hold_ms = 10000;
constexpr uint32_t reset_hint_delay_ms = 700;
constexpr uint32_t max_motion_sample_gap_ms = 320;
constexpr uint32_t reset_done_notice_ms = 1600;
constexpr int tilt_threshold = 4000;
constexpr int held_tilt_threshold = 3200;

constexpr int sprite_width = 15;
constexpr int sprite_height = 9;
constexpr unsigned species_count = static_cast<unsigned>(aquarium::Species::Count);
const char fish_sprites[][sprite_height][sprite_width + 1] = {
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
    {
        "      fffff    ",
        "     fbllddff  ",
        "a   fddldddddf ",
        "aaafbddldddwddf",
        "aaabddddddddedf",
        "aaafbbdddddddf ",
        "a    fbbdddf   ",
        "       ffff    ",
        "               ",
    },
    {
        "      ffffff   ",
        "    fflllddff  ",
        "a  fdllddaaadd ",
        "aafdddddadaawdf",
        "aaabddddddddedf",
        "aafbbddddddddf ",
        "a  fbbddbddf   ",
        "    ffbbbff    ",
        "      fff      ",
    },
    {
        "      ffffff   ",
        "    fbbbbbddf  ",
        "a  fbbdddddddf ",
        "aafbbdddbbdddff",
        "aaabdddbbbddwed",
        "aafbbddddbdddf ",
        "a  fbbddddddf  ",
        "    ffbbdfff   ",
        "      ffff     ",
    },
    {
        "          a    ",
        "         af    ",
        "        afd    ",
        "aa   affdddfff ",
        "aaafabddlllldwf",
        "aaafabddllllled",
        "aa   fbbddddf  ",
        "      fff      ",
        "               ",
    },
    {
        "      ffff     ",
        "    ffllllff   ",
        "f   fdldddddf  ",
        "ffaaddddddwdfff",
        "fffadddddddedd ",
        "ffaabddddddddf ",
        "f   fbbdddbff  ",
        "      ffffa    ",
        "         f     ",
    },
    {
        "       faaff   ",
        "     fddbdff   ",
        "a   fdbldbddf  ",
        "aaafdbldbddwed ",
        "aaabdbddbddedf ",
        "aaafdbddbddddf ",
        "a   fbbdbbbff  ",
        "     faaff     ",
        "               ",
    },
    {
        "     ffffff    ",
        "    fllllldfff ",
        "a   fbddddddddf",
        "aafabddddddwddf",
        "aafabddddddedd ",
        "aafabbbddddddf ",
        "a    fbbbbfff  ",
        "       fff     ",
        "               ",
    },
    {
        "       fffff   ",
        "     fdbllbff  ",
        "a   fdllbdlldf ",
        "aafadlddbdwdff ",
        "afbdlldbddeddf ",
        "aafadldbdlldbf ",
        "a   fdbdllbff  ",
        "      fffbff   ",
        "               ",
    },
    {
        "   ffffff      ",
        "  fdlldddddf   ",
        "aflldldlddldfff",
        "aadlldlddldlwdd",
        "aadbbddldddedda",
        "afbbllldlldldda",
        "  fbbfffffbbf  ",
        "     ffff  fa  ",
        "               ",
    },
    {
        "       fffff   ",
        "     bfllllff  ",
        "a   fdbdldbbdf ",
        "aafdbldlddbwdf ",
        "aaabdldldddedf ",
        "aafdbdldldddff ",
        "a  fbdlddddf   ",
        "    ffbddff    ",
        "      ffff     ",
    },
};
static_assert(sizeof(fish_sprites) / sizeof(fish_sprites[0]) == species_count,
              "Each selectable fish needs a sprite");

struct FishPalette
{
    uint32_t fin;
    uint32_t shadow;
    uint32_t body;
    uint32_t light;
    uint32_t accent;
};

const FishPalette fish_palettes[] = {
    {0x197496, 0x147b8d, 0x1bbed3, 0x88f5e8, 0},
    {0x965025, 0xad6538, 0xf0a44f, 0xffdc93, 0},
    {0x574c9f, 0x7857aa, 0xac7ae1, 0xe5b4fa, 0},
    {0x1930a4, 0x234bbb, 0x367dfe, 0x6cc5ff, 0xffdb38},
    {0xd39b14, 0xd69a18, 0xf8d236, 0xffed80, 0xe97a1e},
    {0x153789, 0x142242, 0x3165ee, 0x89adff, 0xffdf35},
    {0xe07559, 0xf05b48, 0xefbbb0, 0xfff1e5, 0xf83943},
    {0xb82237, 0xb82a42, 0xf24048, 0xff8d79, 0xff654b},
    {0x268a58, 0x16493e, 0x4ad477, 0xb9f992, 0xe96848},
    {0xad329b, 0x871978, 0xee4cbd, 0xff9be9, 0x9b54e4},
    {0x728497, 0x23313f, 0x3c4c5b, 0xecf7f8, 0x98adbc},
    {0x65768d, 0x77869c, 0xa6b9ca, 0xe3f4f3, 0x9faab6},
    {0xa0aaa7, 0x2e3741, 0xe8eedb, 0xf9fff3, 0xf3b847},
};
static_assert(sizeof(fish_palettes) / sizeof(fish_palettes[0]) == species_count,
              "Each selectable fish needs a palette");

aquarium::Tank tank;
aquarium::FishTurn fish_turns[aquarium::fish_capacity];
aquarium::ShakeDetector shake_detector;
aquarium::RealisticScene realistic_scene;
enum class AquariumMode { Inactive, Pixel, Realistic };
AquariumMode aquarium_mode = AquariumMode::Inactive;
lv_obj_t *viewport = nullptr;
lv_obj_t *picker = nullptr;
lv_obj_t *picker_name = nullptr;
lv_obj_t *picker_controls = nullptr;
lv_obj_t *reset_message = nullptr;
uint32_t started_at;
uint32_t last_frame_at;
uint32_t scene_time;
uint32_t bubble_seed;
uint32_t last_save_at;
uint32_t picker_used_at;
struct PickerTilt
{
    ACTIVE_TYPE direction;
    uint32_t since;
    uint32_t wait_ms;
};
PickerTilt picker_tilt{UNKNOWN, 0, picker_confirm_ms};
aquarium::Species selected_species = aquarium::Species::NeonTetra;
bool picker_open;
bool forward_latched;
bool forward_pending;
uint32_t pending_forward_at;
enum class ResetGesture { Idle, Holding, WaitForUpright };
ResetGesture reset_gesture;
uint32_t reset_state_since;
unsigned reset_seconds_shown;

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
    case 'a':
        return palette.accent;
    case 'e':
        return 0x080e17;
    case 'w':
        return 0xf5fffb;
    default:
        return palette.body;
    }
}

void drawFishSprite(lv_draw_ctx_t *ctx, lv_draw_rect_dsc_t &brush, aquarium::Species species,
                    const lv_area_t &bounds, bool faces_right)
{
    if (!_lv_area_is_on(&bounds, ctx->clip_area))
    {
        return;
    }

    const unsigned species_index = static_cast<unsigned>(species);
    const int fish_width = lv_area_get_width(&bounds);
    const int fish_height = lv_area_get_height(&bounds);
    bool eye_drawn = false;
    for (int row = 0; row < sprite_height; ++row)
    {
        const int y = row * fish_height / sprite_height;
        const int height = (row + 1) * fish_height / sprite_height - y;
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
                const int start_x = col * fish_width / sprite_width;
                const int end_x = end * fish_width / sprite_width;
                const int x = faces_right ? start_x : fish_width - end_x;
                const int width = end_x - start_x;
                if (width > 0)
                {
                    drawBlock(ctx, brush, fishColor(pixel, fish_palettes[species_index]),
                              bounds.x1 + x, bounds.y1 + y, width, height);
                    eye_drawn |= pixel == 'e';
                }
            }
            col = end;
        }
    }

    // A narrow sprite may lose its eye when a source row or column scales to zero.
    if (!eye_drawn && fish_width >= 2)
    {
        for (int row = 0; row < sprite_height; ++row)
        {
            const char *pixels = fish_sprites[species_index][row];
            const char *eye = std::strchr(pixels, 'e');
            if (eye != nullptr)
            {
                const int col = static_cast<int>(eye - pixels);
                const int pupil_x = std::max(1, (2 * col + 1) * fish_width / (2 * sprite_width));
                const int x = bounds.x1 + (faces_right ? pupil_x : fish_width - 1 - pupil_x);
                const int y = bounds.y1 + (2 * row + 1) * fish_height / (2 * sprite_height);
                const auto &palette = fish_palettes[species_index];
                drawBlock(ctx, brush, fishColor('w', palette), x + (faces_right ? -1 : 1), y, 1, 1);
                drawBlock(ctx, brush, fishColor('e', palette), x, y, 1, 1);
                break;
            }
        }
    }
}

void drawTurnedPixelFish(lv_draw_ctx_t *ctx, lv_draw_rect_dsc_t &brush, aquarium::Species species,
                         const lv_area_t &bounds, const lv_area_t &area, const aquarium::FishPose &pose)
{
    const unsigned index = static_cast<unsigned>(species);
    const auto &sprite = fish_sprites[index];
    const auto &palette = fish_palettes[index];
    const auto projection = aquarium::projectFish(bounds, area, pose);
    if (!_lv_area_is_on(&projection.area, ctx->clip_area))
    {
        return;
    }

    const lv_opa_t opacity = brush.bg_opa;
    aquarium::drawProjectedFish(ctx, projection, sprite_width, sprite_height, 0,
        [&](int x, int y, lv_color_t &destination) {
            const char pixel = sprite[y][x];
            if (pixel != ' ')
            {
                const lv_color_t color = lv_color_hex(fishColor(pixel, palette));
                destination = opacity == LV_OPA_COVER ? color : lv_color_mix(color, destination, opacity);
            }
        });

    // Place the eye consistently across LVGL buffer strips at sprite sizes too small to sample it reliably.
    if ((projection.width < sprite_width || projection.height < sprite_height) && pose.width_percent >= 65)
    {
        for (int y = 0; y < sprite_height; ++y)
        {
            const char *eye = std::strchr(sprite[y], 'e');
            if (eye != nullptr)
            {
                const int x = static_cast<int>(eye - sprite[y]);
                const auto pupil = projection.projectTexel(x, y, sprite_width, sprite_height);
                const auto highlight = projection.projectTexel(x - 1, y, sprite_width, sprite_height);
                if (highlight.x != pupil.x || highlight.y != pupil.y)
                {
                    drawBlock(ctx, brush, fishColor('w', palette), highlight.x, highlight.y, 1, 1);
                }
                drawBlock(ctx, brush, fishColor('e', palette), pupil.x, pupil.y, 1, 1);
                break;
            }
        }
    }
}

void updateFishTurns(uint32_t elapsed_ms)
{
    const bool realistic = realistic_scene.active();
    for (unsigned index = 0; index < aquarium::fish_capacity; ++index)
    {
        fish_turns[index].update(tank.fish[index], elapsed_ms, realistic);
    }
}

void resetFishTurns()
{
    for (auto &turn : fish_turns)
    {
        turn = {};
    }
    updateFishTurns(0);
}

void drawFish(lv_draw_ctx_t *ctx, lv_draw_rect_dsc_t &brush, const lv_area_t &area, unsigned index)
{
    const aquarium::Fish &fish = tank.fish[index];
    if (fish.life == aquarium::FishLife::Empty)
    {
        return;
    }
    const int width = fish.pixelWidth();
    const int height = fish.pixelHeight();
    const bool dying = fish.life == aquarium::FishLife::Dying;
    constexpr unsigned bob_period_ms = 960;
    const unsigned bob_angle = ((scene_time + index * 137U) % bob_period_ms) * 360U / bob_period_ms;
    const float bob = dying ? 0.0f : lv_trigo_sin(bob_angle) * (1.0f / LV_TRIGO_SIN_MAX);
    const int left = std::max<int>(area.x1, std::min<int>(area.x2 - width + 1,
                                    area.x1 + static_cast<int>(fish.x + 0.5f) - width / 2));
    const int top = std::max<int>(area.y1, std::min<int>(area.y2 - height + 1,
                                   area.y1 + static_cast<int>(fish.y + bob + 0.5f) - height / 2));
    lv_area_t bounds;
    lv_area_set(&bounds, left, top, left + width - 1, top + height - 1);
    brush.bg_opa = dying ? static_cast<lv_opa_t>(LV_OPA_COVER * fish.dying_seconds / aquarium::death_animation_seconds)
                         : static_cast<lv_opa_t>(LV_OPA_COVER);
    if (fish.layer == aquarium::FishLayer::BehindReef)
    {
        brush.bg_opa = static_cast<lv_opa_t>((brush.bg_opa * LV_OPA_80 + 127) / 255);
    }
    const auto pose = fish_turns[index].pose(fish.faces_right);
    if (!realistic_scene.drawFish(ctx, bounds, area, fish.species, pose,
                                 dying ? 0u : scene_time + index * 97, brush.bg_opa))
    {
        if (pose.level())
        {
            drawFishSprite(ctx, brush, fish.species, bounds, pose.faces_right);
        }
        else
        {
            drawTurnedPixelFish(ctx, brush, fish.species, bounds, area, pose);
        }
    }

    if (fish.carrying_food && !dying)
    {
        const int direction = pose.faces_right ? 1 : -1;
        const float reach = width * 0.39f * (1.0f - pose.turn);
        const int mouth_x = std::max<int>(area.x1 + 1, std::min<int>(area.x2 - 1,
                                  left + width / 2 + direction * aquarium::roundedInt(reach)));
        const int mouth_y = std::min<int>(area.y2 - 1, top + height / 2 +
                                  aquarium::roundedInt(reach * aquarium::fishSine(pose.pitch) / aquarium::fish_pixel_unit));
        drawBlock(ctx, brush, 0xf5b65f, mouth_x - 1, mouth_y, 3, 2);
        drawBlock(ctx, brush, 0xffe0a4, mouth_x - 1, mouth_y, 1, 1);
    }
}

void drawPickerPreview(lv_event_t *event)
{
    lv_area_t area;
    lv_obj_get_coords(lv_event_get_target(event), &area);
    lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(event);
    lv_draw_rect_dsc_t brush;
    lv_draw_rect_dsc_init(&brush);
    brush.bg_opa = LV_OPA_COVER;
    brush.radius = 5;
    constexpr int well_width = 78;
    constexpr int well_height = 46;
    const int well_x = area.x1 + 8;
    const int well_y = area.y1 + 8;
    drawBlock(ctx, brush, 0x071218, well_x, well_y, well_width, well_height);

    constexpr int max_width = well_width - 12;
    constexpr int max_height = well_height - 10;
    const aquarium::SpeciesInfo &species = aquarium::speciesInfo(selected_species);
    const int width = std::min(max_width, max_height * species.adult_width / species.adult_height);
    const int height = width * species.adult_height / species.adult_width;
    const int x = well_x + (well_width - width) / 2;
    const int y = well_y + (well_height - height) / 2;
    lv_area_t bounds;
    lv_area_set(&bounds, x, y, x + width - 1, y + height - 1);
    brush.radius = 0;
    if (!realistic_scene.drawFish(ctx, bounds, selected_species, true, scene_time, LV_OPA_COVER))
    {
        drawFishSprite(ctx, brush, selected_species, bounds, true);
    }
}

bool drawTexturedHabitat(lv_draw_ctx_t *ctx, const lv_area_t &area, const aquarium::HabitatPatch &patch, int sway)
{
    const unsigned species = static_cast<unsigned>(patch.species);
    if (!realistic_scene.active() || species >= aquarium::texture::habitat_texture_count)
    {
        return false;
    }

    constexpr int full_width[] = {39, 37, 27, 32, 44};
    static_assert(sizeof(full_width) / sizeof(full_width[0]) == aquarium::texture::habitat_texture_count,
                  "Each habitat texture needs a draw width");
    const auto &info = aquarium::habitatInfo(patch.species);
    const float size = patch.growth * patch.size_percent * 0.01f;
    const int height = std::max(3, static_cast<int>(info.adult_height * size + 0.5f));
    const int width = std::max(3, static_cast<int>(full_width[species] * size + 0.5f));
    const int left = area.x1 + patch.x - width / 2;
    const int base = area.y1 + patch.base_y;
    lv_area_t bounds;
    lv_area_set(&bounds, left, base - height + 1, left + width - 1, base);
    return realistic_scene.drawHabitat(ctx, bounds, patch.species, sway);
}

void drawSeaweed(lv_draw_ctx_t *ctx, lv_draw_rect_dsc_t &brush, const lv_area_t &area, bool foreground)
{
    for (unsigned index = 0; index < aquarium::seaweed_count; ++index)
    {
        const aquarium::HabitatPatch &frond = tank.habitat[index];
        if (frond.foreground != foreground)
        {
            continue;
        }
        const int cycle = static_cast<int>((scene_time / 145 + index * 3) % 16);
        const int sway = cycle < 8 ? cycle - 4 : 12 - cycle;
        if (drawTexturedHabitat(ctx, area, frond, sway))
        {
            continue;
        }
        if (frond.rootOnly())
        {
            drawBlock(ctx, brush, foreground ? 0x38795a : 0x2c5e48,
                      area.x1 + frond.x, area.y1 + frond.base_y + 1, 3, 2);
            continue;
        }
        const int segments = frond.segments();
        const bool fan_leaf = frond.species == aquarium::HabitatSpecies::SeaLettuce;
        const bool beaded_leaf = frond.species == aquarium::HabitatSpecies::Halimeda;
        for (int step = 0; step < segments; ++step)
        {
            const int bend = static_cast<int>(frond.lean * frond.growth * step / segments) +
                             sway * step * step / (segments * segments);
            const int x = area.x1 + frond.x + bend;
            const int y = area.y1 + frond.base_y - step * aquarium::seaweed_segment_height;
            const uint32_t color = step < segments / 2 ? (foreground ? 0x21604a : 0x163a35)
                                                       : (foreground ? 0x3b9e63 : 0x287359);
            const int stem_height = segments == 1 && frond.growth < 0.12f ? 3 : 5;
            drawBlock(ctx, brush, color, x, y, 3, stem_height);
            if (step % 2 != 0 || (beaded_leaf && segments > 1))
            {
                const bool left = (step / 2 + index) % 2 == 0;
                const int leaf_width = fan_leaf ? 6 + index % 3 : 3 + index % 3;
                drawBlock(ctx, brush, foreground ? 0x368d56 : 0x225746,
                          x + (left ? -leaf_width : 3), y - 2, leaf_width, beaded_leaf ? 4 : 3);
            }
        }
    }
}

void drawTorchCoral(lv_draw_ctx_t *ctx, const lv_area_t &area, const aquarium::HabitatPatch &patch, bool foreground)
{
    const int center = area.x1 + patch.x;
    const int base = area.y1 + patch.base_y;
    const float growth = patch.growth * (patch.size_percent * 0.01f);
    const auto scale = [growth](float position) {
        return static_cast<int>(position * growth + (position < 0 ? -0.5f : 0.5f));
    };
    const lv_area_t bounds{area.x1, static_cast<lv_coord_t>(base - scale(60) - 3),
                           area.x2, static_cast<lv_coord_t>(base + 2)};
    if (!_lv_area_is_on(&bounds, ctx->clip_area))
    {
        return;
    }

    lv_draw_rect_dsc_t brush;
    lv_draw_rect_dsc_init(&brush);
    brush.radius = LV_RADIUS_CIRCLE;
    if (patch.rootOnly())
    {
        if (!foreground)
        {
            drawBlock(ctx, brush, 0x64545b, center - 2, base - 1, 5, 3);
        }
        return;
    }

    // Two staggered heads share a short, forked skeleton on the rock.
    if (!foreground)
    {
        drawBlock(ctx, brush, 0x463c45, center - scale(8), base - scale(4),
                  std::max(3, scale(18)), std::max(2, scale(5)));
        drawBlock(ctx, brush, 0x756068, center - scale(6), base - scale(12),
                  std::max(2, scale(7)), std::max(3, scale(14)));
        drawBlock(ctx, brush, 0x66535e, center + scale(5), base - scale(15),
                  std::max(2, scale(6)), std::max(3, scale(14)));
        drawBlock(ctx, brush, 0x998075, center - scale(4), base - scale(7),
                  1, std::max(1, scale(5)));
        drawBlock(ctx, brush, 0x6f3d55, center - scale(14), base - scale(14),
                  std::max(3, scale(17)), std::max(2, scale(5)));
        drawBlock(ctx, brush, 0x644055, center + scale(3), base - scale(17),
                  std::max(3, scale(13)), std::max(2, scale(5)));
    }

    struct Tentacle
    {
        int8_t root_x;
        uint8_t root_height;
        int8_t tip_x;
        uint8_t tip_height;
        int8_t bow;
        int8_t phase;
    };
    constexpr Tentacle tentacles[] = {
        {5, 15, 14, 44, 5, -11}, {6, 15, 24, 38, 7, 16},
        {10, 14, 33, 30, 9, 32}, {13, 13, 33, 23, 8, 46},
        {8, 15, 7, 49, 1, -28}, {11, 15, 23, 48, 5, 6},
        {-12, 11, -29, 24, -6, 32}, {-11, 13, -25, 36, -8, 49},
        {-9, 13, -19, 47, -9, 25}, {-6, 14, -10, 54, -4, -6},
        {-4, 13, 3, 55, 5, 4}, {-2, 12, 14, 39, 10, 20},
        {-8, 12, -14, 32, -1, -17}, {-3, 11, 5, 28, 7, 43},
    };
    constexpr uint32_t colors[][5] = {
        {0x624354, 0x9c5736, 0xc77d36, 0xdb9c49, 0xe4ad5d},
        {0x754151, 0xb96838, 0xe78d38, 0xffb64d, 0xffd783},
    };
    const int current_phase = (scene_time % 3950U) * 360U / 3950U;
    const int flicker_phase = (scene_time % 1620U) * 360U / 1620U;
    const float current = lv_trigo_sin(current_phase) * (10.5f / LV_TRIGO_SIN_MAX);
    lv_draw_line_dsc_t stroke;
    lv_draw_line_dsc_init(&stroke);
    stroke.round_end = 1;

    const unsigned stride = growth < 0.35f ? 2 : 1;
    constexpr unsigned rear_count = 6;
    const unsigned end = foreground ? sizeof(tentacles) / sizeof(tentacles[0]) : rear_count;
    for (unsigned i = foreground ? rear_count : 0; i < end; i += stride)
    {
        const auto &tentacle = tentacles[i];
        const auto &ramp = colors[foreground];
        const float flicker = lv_trigo_sin(flicker_phase + tentacle.phase * 2) * (2.5f / LV_TRIGO_SIN_MAX);
        const float curve = tentacle.bow + current * 0.18f;
        // The water reaches the tips a little later than the middle of each tentacle.
        const float drift = patch.lean + flicker +
                            lv_trigo_sin(current_phase - 36 + tentacle.phase / 3) * (13.0f / LV_TRIGO_SIN_MAX);
        const float lift = lv_trigo_sin(current_phase + 60 + tentacle.phase) * (2.7f / LV_TRIGO_SIN_MAX);
        lv_point_t previous{static_cast<lv_coord_t>(center + scale(tentacle.root_x)),
                            static_cast<lv_coord_t>(base - scale(tentacle.root_height))};
        for (unsigned segment = 0; segment < sizeof(ramp) / sizeof(ramp[0]); ++segment)
        {
            const float progress = (segment + 1) * 0.2f;
            const float progress_squared = progress * progress;
            const float x = tentacle.root_x + (tentacle.tip_x - tentacle.root_x) * progress +
                            4.0f * curve * (progress - progress_squared) + drift * progress_squared;
            const float rise = tentacle.root_height + (tentacle.tip_height - tentacle.root_height) * progress +
                               lift * progress_squared;
            const lv_point_t next{static_cast<lv_coord_t>(center + scale(x)),
                                  static_cast<lv_coord_t>(base - scale(rise))};
            stroke.color = lv_color_hex(ramp[segment]);
            stroke.width = std::max(1, scale(segment < 2 ? 4 : 3));
            lv_draw_line(ctx, &stroke, &previous, &next);
            previous = next;
        }
        if (growth >= 0.20f)
        {
            const int tip_width = std::max(2, scale(foreground ? 4 : 3));
            drawBlock(ctx, brush, foreground ? 0xa8edd7 : 0x75bcb9,
                      previous.x - tip_width / 2, previous.y - 1, tip_width, tip_width);
            if (foreground && tip_width >= 3)
            {
                drawBlock(ctx, brush, 0xe5ffe1, previous.x, previous.y - 1, 1, 1);
            }
        }
    }
}

void drawSoftCoral(lv_draw_ctx_t *ctx, lv_draw_rect_dsc_t &brush, const lv_area_t &area, bool foreground)
{
    struct Stalk
    {
        int root, tip, segments;
    };
    static constexpr Stalk leather[] = {
        {-6, -15, 5}, {-4, -9, 8}, {0, 4, 9}, {3, 16, 6}, {6, 23, 4},
    };
    static constexpr Stalk polyps[] = {
        {-3, -13, 4}, {-2, -6, 6}, {1, 4, 4}, {4, 9, 3},
    };
    struct Colony
    {
        int base_radius, segment_height;
        uint32_t base, stem, polyp, highlight;
        const Stalk *stalks;
        unsigned count;
    };
    constexpr Colony high = {9, 4, 0x573846, 0xb6637e, 0xe68b98, 0xffc4b8,
                             leather, sizeof(leather) / sizeof(leather[0])};
    constexpr Colony low = {7, 3, 0x3e2b53, 0x805b9f, 0xb794cd, 0xe9c7f5,
                            polyps, sizeof(polyps) / sizeof(polyps[0])};
    const Colony &colony = foreground ? low : high;
    const auto &patch = tank.habitat[aquarium::seaweed_count + (foreground ? 1 : 0)];
    constexpr int sway[] = {0, 2, 3, 4, 4, 4, 3, 2, 0, -2, -3, -4, -4, -4, -3, -2};
    constexpr unsigned wave_length = sizeof(sway) / sizeof(sway[0]);
    const int floor = area.y1 + patch.base_y;
    const int center = area.x1 + patch.x;
    unsigned phase = foreground ? scene_time / 125 + 5 : scene_time / 95;
    if (drawTexturedHabitat(ctx, area, patch, sway[phase % wave_length]))
    {
        return;
    }
    if (patch.rootOnly())
    {
        drawBlock(ctx, brush, colony.base, center - 2, floor, 5, 2);
        drawBlock(ctx, brush, colony.stem, center - 1, floor - 1, 2, 2);
        return;
    }
    for (unsigned index = 0; index < colony.count; ++index, ++phase)
    {
        const Stalk &stalk = colony.stalks[index];
        const int root = static_cast<int>(stalk.root * patch.growth);
        const int tip = static_cast<int>(stalk.tip * patch.growth);
        const int grown_height = std::max(1, static_cast<int>(stalk.segments * colony.segment_height * patch.growth + 0.5f));
        const int segments = (grown_height + colony.segment_height - 1) / colony.segment_height;
        int x = center + root;
        int y = floor;
        const int bend = static_cast<int>(sway[phase % wave_length] * patch.growth);
        for (int segment = 1; segment <= segments; ++segment)
        {
            const int next = center + root + (tip - root) * segment / segments +
                             bend * segment * segment / (segments * segments);
            const int next_y = floor - grown_height * segment / segments;
            const int left = std::min(next, x);
            const uint32_t color = segment <= segments / 3 ? colony.base : colony.stem;
            drawBlock(ctx, brush, color, left - 1, next_y, std::abs(next - x) + 3, y - next_y + 1);
            x = next;
            y = next_y;
        }

        const int spread = patch.growth < 0.40f ? 1 : (scene_time / 190 + phase % wave_length) % 8 < 4 ? 3 : 2;
        drawBlock(ctx, brush, colony.polyp, x - spread, y - 1, spread * 2 + 1, 2);
        if (patch.growth >= 0.15f)
        {
            drawBlock(ctx, brush, colony.polyp, x - 1, y - 3, 3, 5);
            drawBlock(ctx, brush, colony.highlight, x, y - 2, 2, 2);
        }
    }
    const int radius = std::max(2, static_cast<int>(colony.base_radius * patch.growth + 0.5f));
    drawBlock(ctx, brush, colony.base, center - radius, floor, radius * 2 + 1, 2);
}

void drawReefImage(lv_draw_ctx_t *ctx, const lv_area_t &area, const lv_img_dsc_t &image, int x, int y)
{
    lv_area_t bounds;
    lv_area_set(&bounds, area.x1 + x, area.y1 + y,
                area.x1 + x + image.header.w - 1, area.y1 + y + image.header.h - 1);
    lv_draw_img_dsc_t image_style;
    lv_draw_img_dsc_init(&image_style);
    lv_draw_img(ctx, &image_style, &bounds, &image);
}

uint32_t bubbleVariation(uint32_t value)
{
    value = (value ^ (value >> 16)) * 0x7feb352du;
    value = (value ^ (value >> 15)) * 0x846ca68bu;
    return value ^ (value >> 16);
}

void drawBubbles(lv_draw_ctx_t *ctx, const lv_area_t &area)
{
    constexpr unsigned bubble_count = 6;
    constexpr int surface_y = 3;
    constexpr uint32_t fade_ms = 200;
    lv_draw_rect_dsc_t ring;
    lv_draw_rect_dsc_init(&ring);
    ring.bg_opa = LV_OPA_TRANSP;
    ring.radius = LV_RADIUS_CIRCLE;
    ring.border_width = 1;
    ring.border_color = lv_color_hex(0x8fd9e3);
    lv_draw_rect_dsc_t highlight;
    lv_draw_rect_dsc_init(&highlight);

    for (unsigned index = 0; index < bubble_count; ++index)
    {
        const uint32_t period = 7900 + index * 610;
        const uint32_t time = scene_time + index * 1730;
        // Derive one stable set of values per ascent so partial redraws agree.
        const uint32_t variation = bubbleVariation(bubble_seed ^ (index + 1) * 0x9e3779b9u ^ (time / period));
        const uint32_t slot_time = time % period;
        const uint32_t delay = variation & 1023u;
        const uint32_t rise_ms = 5200 + ((variation >> 10) & 1023u);
        if (slot_time < delay || slot_time >= delay + rise_ms)
        {
            continue;
        }

        const uint32_t age = slot_time - delay;
        const uint32_t remaining = rise_ms - age;
        const int max_diameter = 5 + ((variation >> 20) & 3u);
        const int diameter = 2 + ((max_diameter - 2) * age + rise_ms / 2) / rise_ms;
        const int source_y = 213 + ((variation >> 24) & 15u);
        const int phase = (age / 132 + index * 3) % 20;
        const int sway = phase < 10 ? phase - 5 : 15 - phase;
        const int x = area.x1 + 13 + static_cast<int>((variation >> 16) % (aquarium::width - 26)) + sway;
        const int y = area.y1 + source_y - (source_y - surface_y) * age / rise_ms;
        lv_area_t bounds;
        lv_area_set(&bounds, x - diameter / 2, y, x - diameter / 2 + diameter - 1, y + diameter - 1);
        ring.border_opa = LV_OPA_90 * std::min(remaining, fade_ms) / fade_ms;
        lv_draw_rect(ctx, &ring, &bounds);

        if (diameter >= 4)
        {
            highlight.bg_opa = ring.border_opa;
            drawBlock(ctx, highlight, 0xe1fffb, bounds.x1 + 1, y + 1, 1, 1);
        }
    }
}

void drawBottomDwellers(lv_draw_ctx_t *ctx, const lv_area_t &area, bool on_reef)
{
    lv_draw_rect_dsc_t shadow;
    lv_draw_rect_dsc_init(&shadow);
    shadow.radius = LV_RADIUS_CIRCLE;
    shadow.bg_opa = LV_OPA_40;
    for (const auto &animal : tank.bottom_dwellers)
    {
        if (!animal.visible() || (animal.feet_y < aquarium::bottom_sand_y) != on_reef)
        {
            continue;
        }
        const int width = animal.pixelWidth();
        const int height = animal.pixelHeight();
        const int left = area.x1 + static_cast<int>(animal.x) - width / 2;
        const int feet = area.y1 + static_cast<int>(animal.feet_y);
        lv_area_t bounds;
        lv_area_set(&bounds, left, feet - height + 1, left + width - 1, feet);
        if (on_reef)
        {
            drawBlock(ctx, shadow, 0x11151b, left + width / 4, feet - 1, width / 2, 3);
        }
        if (!realistic_scene.drawBottomDweller(ctx, bounds, animal.species, animal.faces_right))
        {
            aquarium::drawBottomDweller(ctx, bounds, animal.species, animal.faces_right, animal.moving, scene_time);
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

    const bool textured = realistic_scene.active();
    if (textured)
    {
        realistic_scene.drawBackground(ctx, area);
    }
    else
    {
        drawBlock(ctx, brush, 0x1a2421, area.x1, area.y1 + 212, aquarium::width, 28);
        drawBlock(ctx, brush, 0x30332a, area.x1, area.y1 + 220, aquarium::width, 20);
        drawBlock(ctx, brush, 0x443b30, area.x1, area.y1 + 231, aquarium::width, 9);
    }
    drawSeaweed(ctx, brush, area, false);

    const auto drawLayer = [&](aquarium::FishLayer layer) {
        for (unsigned index = 0; index < aquarium::fish_capacity; ++index)
        {
            if (tank.fish[index].layer == layer)
            {
                drawFish(ctx, brush, area, index);
            }
        }
    };
    drawLayer(aquarium::FishLayer::BehindReef);
    brush.bg_opa = LV_OPA_COVER;
    if (textured)
    {
        realistic_scene.drawReefOcclusion(ctx, area);
    }
    else
    {
        drawReefImage(ctx, area, aquarium_reef, 58, 138);
    }
    // Let reef climbers pass behind the fish swimming in front of the rocks.
    drawBottomDwellers(ctx, area, true);
    drawSoftCoral(ctx, brush, area, false);
    const auto &torch = tank.habitat[aquarium::torch_coral_index];
    drawTorchCoral(ctx, area, torch, false);
    aquarium::drawAnemone(ctx, area, scene_time, tank.anemone_feed_seconds, false);
    drawLayer(aquarium::FishLayer::BehindCoral);
    drawTorchCoral(ctx, area, torch, true);
    aquarium::drawAnemone(ctx, area, scene_time, tank.anemone_feed_seconds, true);
    drawBubbles(ctx, area);
    drawLayer(aquarium::FishLayer::OpenWater);
    brush.bg_opa = LV_OPA_COVER;
    if (!textured)
    {
        drawReefImage(ctx, area, aquarium_foreground_rocks, 32, 201);
    }

    drawBottomDwellers(ctx, area, false);
    drawSeaweed(ctx, brush, area, true);
    drawSoftCoral(ctx, brush, area, true);

    for (const aquarium::Food &pellet : tank.food)
    {
        if (pellet.remaining_seconds > 0.0f)
        {
            drawBlock(ctx, brush, 0xffd576,
                      area.x1 + static_cast<int>(pellet.x), area.y1 + static_cast<int>(pellet.y), 3, 3);
        }
    }
}

const char *saveNamespace()
{
    return aquarium_mode == AquariumMode::Realistic ? "aquarium-real" : "aquarium";
}

void loadTank(uint32_t seed)
{
    aquarium::Tank::Save stored = {};
    Preferences storage;
    bool loaded = false;
    if (storage.begin(saveNamespace(), true))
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
    if (storage.begin(saveNamespace(), false))
    {
        const aquarium::Tank::Save saved = tank.snapshot();
        storage.putBytes("fish", &saved, sizeof(saved));
        storage.end();
    }
}

void refreshPicker()
{
    if (!picker_open)
    {
        lv_obj_add_flag(picker, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    const unsigned count = tank.population();
    lv_label_set_text_fmt(picker_name, "%s\n%u/%u", aquarium::speciesInfo(selected_species).name,
                          count, aquarium::fish_capacity);
    lv_label_set_text_static(picker_controls, count == aquarium::fish_capacity
                                                ? u8"鱼缸已满  左右切换"
                                                : u8"左右切换  后倾添加");
    lv_obj_clear_flag(picker, LV_OBJ_FLAG_HIDDEN);
    lv_obj_invalidate(picker);
}

void updateResetGesture(const ImuAction &motion, uint32_t now, uint32_t sample_gap)
{
    const int roll = -static_cast<int>(motion.v_ay);
    if (reset_gesture == ResetGesture::WaitForUpright)
    {
        if (std::abs(roll) <= neutral_tilt_threshold)
        {
            reset_gesture = ResetGesture::Idle;
        }
        if (reset_gesture == ResetGesture::Idle || now - reset_state_since >= reset_done_notice_ms)
        {
            lv_obj_add_flag(reset_message, LV_OBJ_FLAG_HIDDEN);
        }
        return;
    }

    if (reset_gesture == ResetGesture::Holding && sample_gap > max_motion_sample_gap_ms)
    {
        reset_gesture = ResetGesture::Idle;
        lv_obj_add_flag(reset_message, LV_OBJ_FLAG_HIDDEN);
    }
    const int threshold = reset_gesture == ResetGesture::Holding ? held_tilt_threshold : tilt_threshold;
    if (roll <= threshold || roll <= std::abs(motion.v_ax))
    {
        if (reset_gesture == ResetGesture::Holding)
        {
            reset_gesture = ResetGesture::Idle;
            lv_obj_add_flag(reset_message, LV_OBJ_FLAG_HIDDEN);
        }
        return;
    }
    if (reset_gesture == ResetGesture::Idle)
    {
        reset_gesture = ResetGesture::Holding;
        reset_state_since = now;
        reset_seconds_shown = 0;
    }

    const uint32_t held = now - reset_state_since;
    if (held >= reset_hold_ms)
    {
        tank.resetWithRandomFish(esp_random());
        resetFishTurns();
        saveTank(now);
        shake_detector = {};
        picker_open = false;
        picker_tilt.direction = UNKNOWN;
        forward_pending = false;
        selected_species = aquarium::Species::NeonTetra;
        refreshPicker();
        lv_label_set_text_static(reset_message, u8"已重置  4条鱼");
        lv_obj_clear_flag(reset_message, LV_OBJ_FLAG_HIDDEN);
        reset_gesture = ResetGesture::WaitForUpright;
        reset_state_since = now;
    }
    else if (held >= reset_hint_delay_ms)
    {
        const unsigned seconds_left = (reset_hold_ms - held + 999) / 1000;
        if (seconds_left != reset_seconds_shown)
        {
            reset_seconds_shown = seconds_left;
            lv_label_set_text_fmt(reset_message, u8"重置鱼缸  %u秒", seconds_left);
            lv_obj_clear_flag(reset_message, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

void updatePickerSelection(const ImuAction &motion, uint32_t now, uint32_t sample_gap)
{
    const int roll = std::abs(motion.v_ay);
    const ACTIVE_TYPE direction = motion.v_ay > 0 ? TURN_LEFT : TURN_RIGHT;
    const int threshold = direction == picker_tilt.direction ? held_tilt_threshold : tilt_threshold;
    if (roll <= threshold || roll <= std::abs(motion.v_ax) || (!picker_open && direction == TURN_RIGHT))
    {
        picker_tilt.direction = UNKNOWN;
        return;
    }

    if (picker_open)
    {
        picker_used_at = now;
    }
    if (direction != picker_tilt.direction || sample_gap > max_motion_sample_gap_ms)
    {
        picker_tilt = {direction, now, picker_confirm_ms};
        return;
    }
    if (now - picker_tilt.since < picker_tilt.wait_ms)
    {
        return;
    }

    const bool first_step = picker_tilt.wait_ms == picker_confirm_ms;
    picker_tilt.since = now;
    picker_tilt.wait_ms = first_step ? picker_repeat_delay_ms : picker_repeat_ms;
    if (picker_open)
    {
        const unsigned step = direction == TURN_RIGHT ? 1 : species_count - 1;
        selected_species = static_cast<aquarium::Species>(
            (static_cast<unsigned>(selected_species) + step) % species_count);
    }
    picker_open = true;
    picker_used_at = now;
    refreshPicker();
}

void updatePickerAddition(ACTIVE_TYPE action, uint32_t now)
{
    if (!picker_open || action != UP || forward_latched)
    {
        return;
    }

    // Two forward action samples keep a feed shake from adding a fish.
    if (!forward_pending || now - pending_forward_at > max_motion_sample_gap_ms)
    {
        forward_pending = true;
        pending_forward_at = now;
        return;
    }

    forward_pending = false;
    forward_latched = true;
    picker_used_at = now;
    if (tank.addFish(selected_species))
    {
        updateFishTurns(0);
        saveTank(now);
    }
    refreshPicker();
}

int aquariumInit(AquariumMode mode)
{
    AIO_LVGL_OPERATE_LOCK(
        realistic_scene.close();
        aquarium_mode = mode;
    )
    if (mode == AquariumMode::Realistic)
    {
        const bool loaded = loadTfAquariumTheme();
        Serial.println(loaded ? F("Realistic: TF theme loaded.")
                              : F("Realistic: TF theme unavailable, using pixel graphics."));
    }

    loadTank(esp_random());
    resetFishTurns();
    shake_detector = {};
    started_at = last_frame_at = last_save_at = millis();
    scene_time = 0;
    bubble_seed = esp_random();
    picker_tilt = {UNKNOWN, 0, picker_confirm_ms};
    selected_species = aquarium::Species::NeonTetra;
    picker_open = forward_latched = forward_pending = false;
    reset_gesture = ResetGesture::Idle;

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
    lv_obj_set_style_bg_color(viewport, lv_color_hex(0x24596d), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_color(viewport, lv_color_hex(0x0b1d29), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_dir(viewport, realistic_scene.active() ? LV_GRAD_DIR_NONE : LV_GRAD_DIR_VER, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(viewport, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_add_event_cb(viewport, drawTank, LV_EVENT_DRAW_MAIN, nullptr);

    picker = lv_obj_create(page);
    lv_obj_remove_style_all(picker);
    lv_obj_clear_flag(picker, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(picker, 204, 82);
    lv_obj_align(picker, LV_ALIGN_BOTTOM_MID, 0, -8);
    lv_obj_set_style_bg_color(picker, lv_color_hex(0x0c1920), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(picker, LV_OPA_90, LV_PART_MAIN);
    lv_obj_set_style_radius(picker, 8, LV_PART_MAIN);
    lv_obj_set_style_border_color(picker, lv_color_hex(0x274650), LV_PART_MAIN);
    lv_obj_set_style_border_width(picker, 1, LV_PART_MAIN);
    lv_obj_add_event_cb(picker, drawPickerPreview, LV_EVENT_DRAW_MAIN_END, nullptr);

    picker_name = lv_label_create(picker);
    lv_obj_set_style_text_font(picker_name, &aquarium_picker_font, LV_PART_MAIN);
    lv_obj_set_style_text_color(picker_name, lv_color_hex(0xe0f5f3), LV_PART_MAIN);
    lv_obj_align(picker_name, LV_ALIGN_TOP_LEFT, 95, 12);

    picker_controls = lv_label_create(picker);
    lv_obj_set_style_text_font(picker_controls, &aquarium_picker_font, LV_PART_MAIN);
    lv_obj_set_style_text_color(picker_controls, lv_color_hex(0xa4ded6), LV_PART_MAIN);
    lv_obj_align(picker_controls, LV_ALIGN_BOTTOM_MID, 0, -7);
    refreshPicker();

    reset_message = lv_label_create(page);
    lv_obj_set_style_text_font(reset_message, &aquarium_picker_font, LV_PART_MAIN);
    lv_obj_set_style_text_color(reset_message, lv_color_hex(0xffe5b8), LV_PART_MAIN);
    lv_obj_set_style_bg_color(reset_message, lv_color_hex(0x231a16), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(reset_message, LV_OPA_90, LV_PART_MAIN);
    lv_obj_set_style_radius(reset_message, 6, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(reset_message, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(reset_message, 5, LV_PART_MAIN);
    lv_obj_align(reset_message, LV_ALIGN_TOP_MID, 0, 10);
    lv_obj_add_flag(reset_message, LV_OBJ_FLAG_HIDDEN);
    lv_scr_load(page);
    return 0;
}

int pixelAquariumInit(AppController *)
{
    return aquariumInit(AquariumMode::Pixel);
}

int realisticAquariumInit(AppController *)
{
    return aquariumInit(AquariumMode::Realistic);
}

void aquariumProcess(AppController *sys, const ImuAction *action)
{
    if (action->active == RETURN)
    {
        // The directional MPU rearms RETURN when pitch returns to neutral.
        if (picker_open)
        {
            picker_open = false;
            picker_tilt.direction = UNKNOWN;
            forward_pending = false;
            refreshPicker();
        }
        else
        {
            sys->app_exit();
        }
        return;
    }

    const uint32_t now = millis();
    const uint32_t elapsed = now - last_frame_at;
    const bool frame_due = elapsed >= frame_interval_ms;
    if (frame_due)
    {
        last_frame_at = now;
        scene_time = now - started_at;
        const bool population_changed = tank.update(elapsed / 1000.0f);
        updateFishTurns(elapsed);
        if (population_changed || now - last_save_at >= checkpoint_interval_ms)
        {
            saveTank(now);
        }

        // The first setup pass can run before the MPU6050 has initialized.
        if (scene_time >= 500)
        {
            ImuAction motion = {};
            mpu.getVirtureMotion6(&motion);
            if (!picker_open || reset_gesture == ResetGesture::WaitForUpright)
            {
                updateResetGesture(motion, now, elapsed);
            }
            if (std::abs(motion.v_ax) <= neutral_tilt_threshold)
            {
                forward_latched = forward_pending = false;
            }
            if (shake_detector.sample(motion.v_ax, motion.v_ay, motion.v_az, now) && tank.feed())
            {
                rgb_flash(0, 245, 200);
            }
            updatePickerSelection(motion, now, elapsed);
        }
        const bool picker_expired = picker_open && now - picker_used_at >= picker_timeout_ms;
        if (picker_expired)
        {
            picker_open = false;
            picker_tilt.direction = UNKNOWN;
            forward_pending = false;
        }
        if (picker_expired || (picker_open && population_changed))
        {
            refreshPicker();
        }
    }

    updatePickerAddition(action->active, now);
    if (frame_due)
    {
        // Present the updated positions without waiting for the LVGL refresh timer.
        AIO_LVGL_OPERATE_LOCK(
            lv_obj_invalidate(viewport);
            lv_refr_now(lv_obj_get_disp(viewport));
        )
    }
    vTaskDelay(pdMS_TO_TICKS(5));
}

int aquariumExit(void *)
{
    saveTank(millis());
    AIO_LVGL_OPERATE_LOCK(
        aquarium_mode = AquariumMode::Inactive;
        realistic_scene.close();
    )
    viewport = nullptr;
    picker = nullptr;
    picker_name = nullptr;
    picker_controls = nullptr;
    reset_message = nullptr;
    return 0;
}
}

bool aquariumRealisticActive()
{
    bool active = false;
    AIO_LVGL_OPERATE_LOCK(active = aquarium_mode == AquariumMode::Realistic;)
    return active;
}

bool loadAquariumTheme(fs::FS &storage, const char *directory)
{
    bool loaded = false;
    AIO_LVGL_OPERATE_LOCK(
        if (aquarium_mode == AquariumMode::Realistic)
        {
            loaded = realistic_scene.open(storage, directory != nullptr ? directory : aquarium::texture::directory);
            if (viewport != nullptr)
            {
                lv_obj_set_style_bg_grad_dir(viewport, loaded ? LV_GRAD_DIR_NONE : LV_GRAD_DIR_VER, LV_PART_MAIN);
            }
        }
    )
    return loaded;
}

APP_OBJ aquarium_app = {"Aquarium", &app_aquarium_icon, "", pixelAquariumInit, aquariumProcess,
                        nullptr, aquariumExit, nullptr, true};

APP_OBJ realistic_aquarium_app = {"Realistic", &app_realistic_aquarium_icon, "", realisticAquariumInit,
                                  aquariumProcess, nullptr, aquariumExit, nullptr, true};

#else

bool aquariumRealisticActive()
{
    return false;
}

bool loadAquariumTheme(fs::FS &, const char *)
{
    return false;
}

#endif
