#include "realistic_scene.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <FS.h>

namespace aquarium
{
namespace
{
static_assert(LV_COLOR_DEPTH == 16 && LV_COLOR_16_SWAP == 0 && LV_COLOR_SCREEN_TRANSP == 0 &&
              sizeof(lv_color_t) == 2, "RealisticScene requires an opaque unswapped RGB565 draw buffer");

using texture::readLe16;
using texture::water_side;
using texture::mask_stride;
using texture::sprite_pixel_bytes;
constexpr int water_scale = 2;

uint8_t *readPixels(fs::File &file, std::size_t size)
{
    auto *pixels = static_cast<uint8_t *>(std::malloc(size));
    if (pixels != nullptr && file.read(pixels, size) != size)
    {
        std::free(pixels);
        return nullptr;
    }
    return pixels;
}

uint8_t *readFixedAsset(fs::FS &storage, const char *path, std::size_t size)
{
    auto file = storage.open(path, FILE_READ);
    if (!file || file.isDirectory() || file.size() != size)
    {
        return nullptr;
    }
    return readPixels(file, size);
}

// The 120-pixel texture is enlarged by duplicating each RGB565 pixel.
void copyWaterRow(lv_color_t *destination, const uint8_t *source, int first_x, int last_x)
{
    int x = first_x;
    const uint8_t *pixel = source + (x / water_scale) * 2;
    if (x % water_scale != 0)
    {
        destination++->full = readLe16(pixel);
        pixel += 2;
        ++x;
    }
    for (; x + 1 <= last_x; x += water_scale, destination += water_scale, pixel += 2)
    {
        const uint16_t color = readLe16(pixel);
        destination[0].full = color;
        destination[1].full = color;
    }
    if (x <= last_x)
    {
        destination->full = readLe16(pixel);
    }
}

struct DrawTarget
{
    lv_area_t visible;
    lv_color_t *first;
    std::size_t stride;

    lv_color_t *row(int y) const
    {
        return first + (y - visible.y1) * stride;
    }
};

bool clipTarget(lv_draw_ctx_t *ctx, const lv_area_t &bounds, DrawTarget &target, int horizontal_shift = 0)
{
    if (ctx == nullptr || ctx->buf == nullptr || ctx->buf_area == nullptr || ctx->clip_area == nullptr)
    {
        return false;
    }

    const lv_area_t &buffer = *ctx->buf_area;
    const lv_area_t &clip = *ctx->clip_area;
    const int left = bounds.x1 + std::min(0, horizontal_shift);
    const int right = bounds.x2 + std::max(0, horizontal_shift);
    target.visible = {
        static_cast<lv_coord_t>(std::max<int>(left, std::max(clip.x1, buffer.x1))),
        std::max(bounds.y1, std::max(clip.y1, buffer.y1)),
        static_cast<lv_coord_t>(std::min<int>(right, std::min(clip.x2, buffer.x2))),
        std::min(bounds.y2, std::min(clip.y2, buffer.y2))
    };
    if (target.visible.x1 > target.visible.x2 || target.visible.y1 > target.visible.y2)
    {
        return false;
    }

    target.stride = buffer.x2 - buffer.x1 + 1;
    target.first = static_cast<lv_color_t *>(ctx->buf) +
                   (target.visible.y1 - buffer.y1) * target.stride + (target.visible.x1 - buffer.x1);
    return true;
}

inline void blendSpritePixel(const uint8_t *pixel, lv_opa_t opacity, lv_color_t &destination)
{
    // LVGL quantizes the fast RGB565 blend factor to multiples of 1/32.
    constexpr unsigned transparent_alpha = LV_COLOR_MIX_ROUND_OFS == 0 ? 3u : 0u;
    constexpr unsigned opaque_alpha = LV_COLOR_MIX_ROUND_OFS == 0 ? 252u : 255u;
    const unsigned alpha = opacity == LV_OPA_COVER ? pixel[2] : (pixel[2] * opacity + 127) / 255;
    if (alpha > transparent_alpha)
    {
        lv_color_t color;
        color.full = readLe16(pixel);
        destination = alpha >= opaque_alpha ? color : lv_color_mix(color, destination, alpha);
    }
}

lv_area_t fitSprite(const lv_area_t &bounds, const texture::Sprite &sprite, bool at_bottom)
{
    const int width = lv_area_get_width(&bounds);
    const int height = lv_area_get_height(&bounds);
    const int fitted_width = std::max(1, std::min(width, height * sprite.width / sprite.height));
    const int fitted_height = std::max(1, std::min(height, width * sprite.height / sprite.width));
    const int left = bounds.x1 + (width - fitted_width) / 2;
    const int top = at_bottom ? bounds.y2 - fitted_height + 1 : bounds.y1 + (height - fitted_height) / 2;
    lv_area_t fitted;
    lv_area_set(&fitted, left, top, left + fitted_width - 1, top + fitted_height - 1);
    return fitted;
}
}

RealisticScene::~RealisticScene()
{
    close();
}

void RealisticScene::close()
{
    std::free(water_);
    water_ = nullptr;
    std::free(rock_mask_);
    rock_mask_ = nullptr;
    for (auto &sprite : fish_)
    {
        std::free(sprite.pixels);
        sprite = {};
    }
    for (auto &sprite : habitat_)
    {
        std::free(sprite.pixels);
        sprite = {};
    }
}

bool RealisticScene::open(fs::FS &storage, const char *directory)
{
    close();
    char path[texture::path_capacity];
    texture::path(path, directory, texture::water_id);
    water_ = readFixedAsset(storage, path, texture::water_bytes);
    if (water_ == nullptr)
    {
        return false;
    }
    texture::path(path, directory, texture::mask_id);
    rock_mask_ = readFixedAsset(storage, path, texture::mask_bytes);

    std::size_t bytes_left = texture::sprite_budget;
    for (unsigned i = 0; i < static_cast<unsigned>(Species::Count); ++i)
    {
        texture::path(path, directory, texture::first_fish + i);
        loadOverride(storage, path, texture::fish_sprites[i], fish_[i], bytes_left);
    }
    for (unsigned i = 0; i < texture::habitat_texture_count; ++i)
    {
        texture::path(path, directory, texture::first_habitat + i);
        loadOverride(storage, path, texture::habitat_sprites[i], habitat_[i], bytes_left);
    }
    return true;
}

void RealisticScene::loadOverride(fs::FS &storage, const char *path, const texture::Sprite &builtin,
                                 CachedSprite &sprite, std::size_t &bytes_left)
{
    if (!storage.exists(path))
    {
        return;
    }
    uint8_t header[texture::sprite_header_bytes];
    auto file = storage.open(path, FILE_READ);
    if (!file || file.isDirectory() || file.read(header, sizeof(header)) != sizeof(header))
    {
        return;
    }
    const std::size_t bytes = texture::spritePixelBytes(header);
    if (bytes == 0 || bytes > bytes_left || file.size() != sizeof(header) + bytes)
    {
        return;
    }

    const uint16_t width = readLe16(header + 4);
    const uint16_t height = readLe16(header + 6);
    auto *pixels = readPixels(file, bytes);
    if (pixels == nullptr)
    {
        return;
    }
    if (width == builtin.width && height == builtin.height && std::memcmp(pixels, builtin.pixels, bytes) == 0)
    {
        // Keep the identical stock texture in flash and save heap for LVGL.
        std::free(pixels);
        return;
    }
    sprite = {pixels, width, height};
    bytes_left -= bytes;
}

bool RealisticScene::active() const
{
    return water_ != nullptr;
}

void RealisticScene::drawBackground(lv_draw_ctx_t *ctx, const lv_area_t &area) const
{
    drawBackdrop(ctx, area, nullptr);
}

void RealisticScene::drawReefOcclusion(lv_draw_ctx_t *ctx, const lv_area_t &area) const
{
    if (rock_mask_ != nullptr)
    {
        drawBackdrop(ctx, area, rock_mask_);
    }
}

void RealisticScene::drawBackdrop(lv_draw_ctx_t *ctx, const lv_area_t &area, const uint8_t *mask) const
{
    DrawTarget target;
    if (!active() || !clipTarget(ctx, area, target))
    {
        return;
    }

    // Reuse each expanded row for both display rows, including clipped strips.
    const int first_x = target.visible.x1 - area.x1;
    const int last_x = std::min<int>(target.visible.x2 - area.x1, water_side * water_scale - 1);
    const int bottom = std::min<int>(target.visible.y2, area.y1 + water_side * water_scale - 1);
    if (last_x < first_x)
    {
        return;
    }

    for (int y = target.visible.y1; y <= bottom;)
    {
        const int local_y = y - area.y1;
        const int source_y = local_y / water_scale;
        const uint8_t *source = water_ + source_y * water_side * 2;
        lv_color_t *destination = target.row(y);
        const bool repeat_row = local_y % water_scale == 0 && y < bottom;

        if (mask == nullptr)
        {
            copyWaterRow(destination, source, first_x, last_x);
            if (repeat_row)
            {
                std::memcpy(destination + target.stride, destination,
                            (last_x - first_x + 1) * sizeof(lv_color_t));
            }
        }
        else
        {
            const uint8_t *mask_row = mask + source_y * mask_stride;
            for (int source_x = first_x / water_scale; source_x <= last_x / water_scale; ++source_x)
            {
                if ((mask_row[source_x / 8] & (1u << (source_x % 8))) == 0)
                {
                    continue;
                }

                const uint16_t color = readLe16(source + source_x * 2);
                const int first = std::max(first_x, source_x * water_scale) - first_x;
                const int last = std::min(last_x, source_x * water_scale + water_scale - 1) - first_x;
                for (int offset = first; offset <= last; ++offset)
                {
                    destination[offset].full = color;
                    if (repeat_row)
                    {
                        destination[target.stride + offset].full = color;
                    }
                }
            }
        }
        y += repeat_row ? water_scale : 1;
    }
}

void RealisticScene::drawSprite(lv_draw_ctx_t *ctx, const lv_area_t &bounds, const texture::Sprite &sprite,
                               bool faces_right, int tail_shift, int sway, lv_opa_t opacity)
{
    const int draw_width = bounds.x2 - bounds.x1 + 1;
    const int draw_height = bounds.y2 - bounds.y1 + 1;
    if (opacity == LV_OPA_TRANSP || draw_width <= 0 || draw_height <= 0)
    {
        return;
    }

    const int sway_limit = draw_width / 4;
    const int tip_shift = draw_height > 1 ? std::min(sway_limit, std::max(-sway_limit, sway)) : 0;
    DrawTarget target;
    if (!clipTarget(ctx, bounds, target, tip_shift))
    {
        return;
    }

    const int height_span = std::max(1, draw_height - 1);
    const int tail_width = tail_shift != 0 && draw_height >= 5 && draw_width >= 8 ? draw_width / 4 : 0;
    const auto sourceRow = [&](int y) -> const uint8_t * {
        if (y < 0 || y >= draw_height)
        {
            return nullptr;
        }
        const int row = (y * sprite.height + sprite.height / 2) / draw_height;
        return sprite.pixels + row * sprite.width * sprite_pixel_bytes;
    };

    for (int y = target.visible.y1; y <= target.visible.y2; ++y)
    {
        const int bend = tip_shift * (bounds.y2 - y) / height_span;
        const int row_left = bounds.x1 + bend;
        const int first_x = std::max<int>(target.visible.x1, row_left);
        const int last_x = std::min<int>(target.visible.x2, bounds.x2 + bend);
        if (first_x > last_x)
        {
            continue;
        }

        const int local_y = y - bounds.y1;
        const uint8_t *body = sourceRow(local_y);
        const uint8_t *tail = tail_width > 0 ? sourceRow(local_y - tail_shift) : body;
        lv_color_t *destination = target.row(y) + (first_x - target.visible.x1);
        for (int x = first_x; x <= last_x; ++x, ++destination)
        {
            const int local_x = x - row_left;
            // Apply horizontal mirroring before sampling and bending the rear quarter.
            const int facing_x = faces_right ? local_x : draw_width - 1 - local_x;
            const uint8_t *row = facing_x < tail_width ? tail : body;
            if (row == nullptr)
            {
                continue;
            }

            const int column = (facing_x * sprite.width + sprite.width / 2) / draw_width;
            const uint8_t *pixel = row + column * sprite_pixel_bytes;
            blendSpritePixel(pixel, opacity, *destination);
        }
    }
}

bool RealisticScene::drawFish(lv_draw_ctx_t *ctx, const lv_area_t &bounds, Species species, bool faces_right,
                             uint32_t phase_ms, lv_opa_t opacity) const
{
    return drawFish(ctx, bounds, bounds, species, {0, 100, faces_right}, phase_ms, opacity);
}

bool RealisticScene::drawFish(lv_draw_ctx_t *ctx, const lv_area_t &bounds, const lv_area_t &viewport,
                             Species species, const FishPose &pose, uint32_t phase_ms, lv_opa_t opacity) const
{
    const unsigned index = static_cast<unsigned>(species);
    if (!active() || index >= static_cast<unsigned>(Species::Count))
    {
        return false;
    }

    if (opacity == LV_OPA_TRANSP || lv_area_get_width(&bounds) <= 0 || lv_area_get_height(&bounds) <= 0)
    {
        return true;
    }

    const auto sprite = fish_[index].withFallback(texture::fish_sprites[index]);
    const lv_area_t fitted = fitSprite(bounds, sprite, false);
    constexpr int tail_wave[] = {0, 1, 0, -1};
    const int tail_shift = tail_wave[(phase_ms / 125) % 4];
    if (pose.level())
    {
        drawSprite(ctx, fitted, sprite, pose.faces_right, tail_shift, 0, opacity);
    }
    else
    {
        const auto projection = projectFish(fitted, viewport, pose);
        drawProjectedFish(ctx, projection, sprite.width, sprite.height, tail_shift,
            [&](int x, int y, lv_color_t &destination) {
                blendSpritePixel(sprite.pixels + (y * sprite.width + x) * sprite_pixel_bytes, opacity, destination);
            });
    }
    return true;
}

bool RealisticScene::drawHabitat(lv_draw_ctx_t *ctx, const lv_area_t &bounds, HabitatSpecies species, int sway) const
{
    const unsigned index = static_cast<unsigned>(species);
    if (!active() || index >= texture::habitat_texture_count)
    {
        return false;
    }
    const auto sprite = habitat_[index].withFallback(texture::habitat_sprites[index]);
    drawSprite(ctx, bounds, sprite, true, 0, sway, LV_OPA_COVER);
    return true;
}

bool RealisticScene::drawBottomDweller(lv_draw_ctx_t *ctx, const lv_area_t &bounds,
                                      BottomSpecies species, bool faces_right) const
{
    const unsigned index = static_cast<unsigned>(species);
    if (!active() || index >= bottom_dweller_count)
    {
        return false;
    }
    if (lv_area_get_width(&bounds) > 0 && lv_area_get_height(&bounds) > 0)
    {
        const auto &sprite = texture::bottom_sprites[index];
        drawSprite(ctx, fitSprite(bounds, sprite, true), sprite, faces_right, 0, 0, LV_OPA_COVER);
    }
    return true;
}
}
