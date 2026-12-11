#pragma once

#include "aquarium_model.h"

#include <cstddef>
#include <cstdio>
#include <cstring>

namespace aquarium
{
namespace texture
{
constexpr char directory[] = "/aquarium/realistic";
constexpr unsigned water_id = 0;
constexpr unsigned mask_id = 1;
constexpr unsigned first_fish = 2;
constexpr unsigned first_habitat = first_fish + static_cast<unsigned>(Species::Count);
// The torch coral is drawn by the firmware. TF packs retain the original habitat texture IDs.
constexpr unsigned habitat_texture_count = static_cast<unsigned>(HabitatSpecies::DragonSoulTorch);
constexpr unsigned asset_count = first_habitat + habitat_texture_count;
constexpr std::size_t path_capacity = 64;

constexpr int water_side = 120;
constexpr std::size_t water_bytes = water_side * water_side * 2;
constexpr int mask_stride = water_side / 8;
constexpr std::size_t mask_bytes = water_side * mask_stride;
constexpr std::size_t sprite_budget = 24 * 1024;
constexpr std::size_t sprite_header_bytes = 8;
constexpr std::size_t sprite_pixel_bytes = 3;

struct Sprite
{
    const uint8_t *pixels;
    uint16_t width;
    uint16_t height;
};

extern const Sprite fish_sprites[];
extern const Sprite fish_front_sprites[];
extern const Sprite habitat_sprites[];
extern const Sprite bottom_sprites[];

inline void path(char (&result)[path_capacity], const char *folder, unsigned id)
{
    if (id == water_id || id == mask_id)
    {
        ::snprintf(result, sizeof(result), "%s/%s", folder,
                   id == water_id ? "water.rgb565" : "rock.mask");
    }
    else if (id < first_habitat)
    {
        ::snprintf(result, sizeof(result), "%s/fish_%02u.r565a", folder, id - first_fish);
    }
    else
    {
        ::snprintf(result, sizeof(result), "%s/habitat_%02u.r565a", folder, id - first_habitat);
    }
}

inline uint16_t readLe16(const uint8_t *bytes)
{
    return static_cast<uint16_t>(bytes[0] | (bytes[1] << 8));
}

inline std::size_t spritePixelBytes(const uint8_t *header)
{
    const uint16_t source_width = readLe16(header + 4);
    const uint16_t source_height = readLe16(header + 6);
    if (std::memcmp(header, "R5A1", 4) != 0 || source_width == 0 || source_width > width ||
        source_height == 0 || source_height > height)
    {
        return 0;
    }
    return static_cast<std::size_t>(source_width) * source_height * sprite_pixel_bytes;
}
}
}
