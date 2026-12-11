#include "realistic_scene.h"
#include "aquarium_reef_openings.h"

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

// LVGL quantizes the fast RGB565 blend factor to multiples of 1/32.
constexpr unsigned transparent_alpha = LV_COLOR_MIX_ROUND_OFS == 0 ? 3u : 0u;
constexpr unsigned opaque_alpha = LV_COLOR_MIX_ROUND_OFS == 0 ? 252u : 255u;

inline void blendSpritePixel(const uint8_t *pixel, lv_opa_t opacity, lv_color_t &destination)
{
    const unsigned alpha = opacity == LV_OPA_COVER ? pixel[2] : (pixel[2] * opacity + 127) / 255;
    if (alpha > transparent_alpha)
    {
        lv_color_t color;
        color.full = readLe16(pixel);
        destination = alpha >= opaque_alpha ? color : lv_color_mix(color, destination, alpha);
    }
}

const uint8_t *turnTexel(const texture::Sprite &sprite, int x, int y, int width, int height)
{
    if (x < 0 || x >= width || y < 0 || y >= height)
    {
        return nullptr;
    }
    const int source_x = (x * sprite.width + sprite.width / 2) / width;
    const int source_y = (y * sprite.height + sprite.height / 2) / height;
    return sprite.pixels + (source_y * sprite.width + source_x) * sprite_pixel_bytes;
}

// Mix the views together before blending against the water. Let the rear show through
// wherever the front silhouette leaves room, even at the midpoint of the reversal.
void blendTurnViews(const uint8_t *side, const uint8_t *front, unsigned front_weight,
                    unsigned rear_weight, lv_opa_t opacity, lv_color_t &destination)
{
    if (front_weight == 0 || (front_weight == 255 && rear_weight == 0))
    {
        const auto *pixel = front_weight == 0 ? side : front;
        if (pixel != nullptr)
        {
            blendSpritePixel(pixel, opacity, destination);
        }
        return;
    }

    const unsigned front_alpha = front != nullptr ? front[2] * front_weight : 0;
    const unsigned exposed = front_weight - (front_alpha + 127) / 255;
    const unsigned side_weight = 255 - front_weight + (exposed * rear_weight + 127) / 255;
    const unsigned side_alpha = side != nullptr ? side[2] * side_weight : 0;
    const unsigned total = side_alpha + front_alpha;
    constexpr unsigned alpha_scale = 255 * 255;
    const unsigned alpha = (total * opacity + alpha_scale / 2) / alpha_scale;
    if (alpha <= transparent_alpha)
    {
        return;
    }

    lv_color_t color;
    if (side_alpha == 0)
    {
        color.full = readLe16(front);
    }
    else if (front_alpha == 0)
    {
        color.full = readLe16(side);
    }
    else
    {
        lv_color_t side_color, front_color;
        side_color.full = readLe16(side);
        front_color.full = readLe16(front);
        color = lv_color_mix(front_color, side_color, (front_alpha * 255 + total / 2) / total);
    }
    destination = alpha >= opaque_alpha ? color : lv_color_mix(color, destination, alpha);
}

struct BodyJoint
{
    float x;
    float y;
};

struct SideSpan
{
    int first;
    int end;
    int texel;
    int texel_step;
    int bend;
    int bend_step;
};

SideSpan projectSpan(BodyJoint start, BodyJoint finish, int first_texel, int end_texel, float row_scale)
{
    const int first = static_cast<int>(std::ceil(std::min(start.x, finish.x) - 0.5f));
    const int end = static_cast<int>(std::ceil(std::max(start.x, finish.x) - 0.5f));
    const float span = finish.x - start.x;
    if (first == end || first_texel == end_texel || std::abs(span) < 0.25f)
    {
        return {};
    }

    // Project the contiguous source sections through shared joints. Either direction
    // is valid, so the tail can still show its old side while the head turns away.
    const float position = (first + 0.5f - start.x) / span;
    const int texel_count = end_texel - first_texel;
    const float rise = finish.y - start.y;
    return {first, end, roundedInt((first_texel + position * texel_count) * fish_pixel_unit),
            roundedInt(texel_count * fish_pixel_unit / span),
            roundedInt((start.y + position * rise) * row_scale), roundedInt(rise * row_scale / span)};
}

const uint8_t *spanTexel(const SideSpan &span, const texture::Sprite &sprite, int x, int row, int &column)
{
    if (x < span.first || x >= span.end)
    {
        return nullptr;
    }

    const int dx = x - span.first;
    const unsigned line = static_cast<unsigned>(row - span.bend - dx * span.bend_step);
    if (line >= sprite.height * static_cast<unsigned>(fish_pixel_unit))
    {
        return nullptr;
    }

    column = std::min<int>(sprite.width - 1, std::max(0, (span.texel + dx * span.texel_step) / fish_pixel_unit));
    return sprite.pixels + (line / fish_pixel_unit * sprite.width + column) * sprite_pixel_bytes;
}

void drawSwimmingFish(lv_draw_ctx_t *ctx, const lv_area_t &bounds, const lv_area_t &viewport,
                      const texture::Sprite &side, const texture::Sprite *front,
                      const FishPose &pose, float beat_strength, int tail_shift, lv_opa_t opacity)
{
    if (ctx == nullptr || ctx->buf == nullptr || ctx->clip_area == nullptr || ctx->buf_area == nullptr)
    {
        return;
    }

    const int width = lv_area_get_width(&bounds);
    const int height = lv_area_get_height(&bounds);
    const int direction = pose.faces_right ? 1 : -1;
    const float turn = std::max(0.0f, std::min(1.0f, pose.turn));
    const float side_fraction = 1.0f - turn;
    const float head_side = direction * side_fraction;
    const auto &swim = pose.swim;
    const float hips_side = swim.tracked ? swim.hips_side : head_side;
    const float tail_side = swim.tracked ? swim.tail_side : head_side;

    const float mix = std::max(0.0f, std::min(1.0f, (turn - 0.28f) / 0.48f));
    const unsigned front_weight = front != nullptr ? roundedInt(255 * mix * mix * (3.0f - 2.0f * mix)) : 0;
    const int front_height = std::max(1, roundedInt(height * 0.92f));
    const int front_width = front != nullptr ? std::max(1, std::min(width,
        roundedInt(float(front_height) * front->width / front->height))) : 1;
    float hips_beat = 0.0f;
    float tail_beat = 0.0f;
    if (beat_strength > 0.0f)
    {
        const float scale = beat_strength / fish_pixel_unit;
        hips_beat = fishSine(swim.phase - 65.0f) * scale;
        tail_beat = fishSine(swim.phase - 135.0f) * scale;
    }
    const float hips_lag = std::min(1.0f, 1.6f * std::abs(hips_side - head_side));
    const float tail_lag = std::min(1.0f, 1.8f * std::abs(tail_side - hips_side));
    const float hips_bend = height * (0.075f * hips_beat + 0.085f * hips_lag);
    const float tail_bend = hips_bend + height * (0.19f * tail_beat - 0.18f * tail_lag) +
                            (height >= 5 ? 2 * tail_shift : 0);

    const int shoulder_texel = roundedInt(side.width * 0.60f);
    const int peduncle_texel = roundedInt(side.width * 0.24f);
    const float texel_width = float(width) / side.width;
    const float shoulder = shoulder_texel * texel_width;
    const float peduncle = peduncle_texel * texel_width;
    // Retain a narrow forebody for texture overrides that have only side art.
    const float head_projection = front != nullptr ? head_side : direction * (0.48f + 0.52f * side_fraction);
    const BodyJoint root{width * 0.5f + (shoulder - width * 0.5f) * head_side, 0.0f};
    const BodyJoint nose{root.x + (width - shoulder) * head_projection, 0.0f};
    const BodyJoint hips{root.x - (shoulder - peduncle) * hips_side * (1.0f - 0.12f * std::abs(hips_beat)), hips_bend};
    const BodyJoint tail{hips.x - peduncle * tail_side * (1.0f - 0.33f * std::abs(tail_beat)), tail_bend};

    // Leave room for the sweep before pitching the canvas around its original center.
    const float left = std::min(nose.x, std::min(hips.x, tail.x));
    const float right = std::max(nose.x, std::max(hips.x, tail.x));
    const int pad_x = static_cast<int>(std::ceil(std::max(0.0f, std::max(-left, right - width))));
    const int pad_y = static_cast<int>(std::ceil(std::max(std::abs(hips.y), std::abs(tail.y))));
    lv_area_t canvas_bounds;
    lv_area_set(&canvas_bounds, bounds.x1 - pad_x, bounds.y1 - pad_y, bounds.x2 + pad_x, bounds.y2 + pad_y);
    // The nose angle in screen space passes through level as the fish faces the viewer.
    const FishPose canvas{head_side * pose.pitch, 100, true, 0.0f, {}};
    const auto projection = projectFish(canvas_bounds, viewport, canvas);
    lv_area_t visible;
    if (!_lv_area_intersect(&visible, &projection.area, ctx->clip_area))
    {
        return;
    }

    const float row_scale = float(side.height * fish_pixel_unit) / height;
    const int row_step = roundedInt(row_scale);
    const SideSpan spans[] = {
        projectSpan(root, nose, shoulder_texel, side.width, row_scale),
        projectSpan(hips, root, peduncle_texel, shoulder_texel, row_scale),
        projectSpan(tail, hips, 0, peduncle_texel, row_scale),
    };
    if (front_weight == 0 && head_side * hips_side > 0.0f && head_side * tail_side > 0.0f)
    {
        // During straight swimming the spans are disjoint, so each pixel needs a single sample.
        const int root_x = static_cast<int>(std::ceil(root.x - 0.5f));
        const int hips_x = static_cast<int>(std::ceil(hips.x - 0.5f));
        drawProjectedFish(ctx, projection, projection.width, projection.height, 0,
            [&](int x, int y, lv_color_t &destination) {
                x -= pad_x;
                const bool forebody = pose.faces_right ? x >= root_x : x < root_x;
                const bool peduncle_side = pose.faces_right ? x >= hips_x : x < hips_x;
                const auto &span = spans[forebody ? 0 : (peduncle_side ? 1 : 2)];
                int column;
                const auto *pixel = spanTexel(span, side, x, row_step * (y - pad_y) + row_step / 2, column);
                if (pixel != nullptr)
                {
                    blendSpritePixel(pixel, opacity, destination);
                }
            });
        return;
    }

    const int front_left = (width - front_width) / 2 +
                           roundedInt(root.x - width * 0.5f + 0.45f * (nose.x - root.x) * (1.0f - mix));
    const int front_top = (height - front_height) / 2;
    const int rear_ramp = 255 * fish_pixel_unit / std::max(1, (shoulder_texel - peduncle_texel) * 2 / 3);
    drawProjectedFish(ctx, projection, projection.width, projection.height, 0,
        [&](int x, int y, lv_color_t &destination) {
            x -= pad_x;
            y -= pad_y;
            const auto *front_pixel = front_weight == 0 ? nullptr : turnTexel(*front, x - front_left, y - front_top,
                                                                             front_width, front_height);
            if (front_weight == 255 && front_pixel != nullptr && front_pixel[2] >= opaque_alpha)
            {
                blendSpritePixel(front_pixel, opacity, destination);
                return;
            }

            const uint8_t *side_pixel = nullptr;
            unsigned rear_weight = 0;
            const int row = row_step * y + row_step / 2;
            // Overlapping spans are sampled from the head toward the back.
            for (unsigned i = front_weight == 255 ? 1 : 0; i < 3; ++i)
            {
                int column;
                const auto *pixel = spanTexel(spans[i], side, x, row, column);
                if (pixel != nullptr && pixel[2] > transparent_alpha)
                {
                    side_pixel = pixel;
                    if (front_weight != 0 && column < shoulder_texel)
                    {
                        rear_weight = std::min(255, (shoulder_texel - column) * rear_ramp / fish_pixel_unit);
                    }
                    break;
                }
            }
            blendTurnViews(side_pixel, front_pixel, front_weight, rear_weight, opacity, destination);
        });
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
    prepareReefOpenings(water_, rock_mask_);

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
    return drawFish(ctx, bounds, bounds, species, {0, 100, faces_right, 0.0f, {}}, phase_ms, opacity);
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

    lv_area_t clip;
    if (ctx == nullptr || ctx->clip_area == nullptr || !_lv_area_intersect(&clip, ctx->clip_area, &viewport))
    {
        return true;
    }
    lv_draw_ctx_t clipped = *ctx;
    clipped.clip_area = &clip;
    ctx = &clipped;

    const auto sprite = fish_[index].withFallback(texture::fish_sprites[index]);
    const lv_area_t fitted = fitSprite(bounds, sprite, false);
    const auto &swim = pose.swim;
    const float direction = pose.faces_right ? 1.0f : -1.0f;
    const float beat_strength = swim.tracked ? std::max(0.0f, swim.effort - 0.015f) : 0.0f;
    int tail_shift = 0;
    if (!swim.tracked)
    {
        const unsigned angle = (phase_ms % 500U) * 360U / 500U;
        const int amplitude = lv_area_get_height(&fitted) >= 24 ? 2 : 1;
        tail_shift = roundedInt(lv_trigo_sin(angle) * (float(amplitude) / LV_TRIGO_SIN_MAX));
    }
    if (pose.turn > 0.0f ||
        (swim.tracked && (beat_strength > 0.0f || swim.hips_side != direction || swim.tail_side != direction)))
    {
        const auto *front = fish_[index].pixels == nullptr ? &texture::fish_front_sprites[index] : nullptr;
        drawSwimmingFish(ctx, fitted, viewport, sprite, front, pose, beat_strength, tail_shift, opacity);
    }
    else if (pose.level())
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
