#ifndef AQUARIUM_REALISTIC_SCENE_H
#define AQUARIUM_REALISTIC_SCENE_H

#include "realistic_assets.h"
#include "aquarium_fish_draw.h"
#include "lvgl.h"

#include <cstddef>

namespace fs
{
class FS;
}

namespace aquarium
{
class RealisticScene
{
public:
    RealisticScene() = default;
    ~RealisticScene();
    RealisticScene(const RealisticScene &) = delete;
    RealisticScene &operator=(const RealisticScene &) = delete;

    // Replaces the cache. A valid water.rgb565 enables the scene.
    bool open(fs::FS &storage, const char *directory = texture::directory);
    void close();
    bool active() const;
    void drawBackground(lv_draw_ctx_t *ctx, const lv_area_t &area) const;
    void drawReefOcclusion(lv_draw_ctx_t *ctx, const lv_area_t &area) const;

    // Sources face right and are aspect-fitted inside bounds.
    bool drawFish(lv_draw_ctx_t *ctx, const lv_area_t &bounds, Species species, bool faces_right,
                  uint32_t phase_ms, lv_opa_t opacity) const;
    bool drawFish(lv_draw_ctx_t *ctx, const lv_area_t &bounds, const lv_area_t &viewport, Species species,
                  const FishPose &pose, uint32_t phase_ms, lv_opa_t opacity) const;
    // Sway moves the tip by up to a quarter of the width. The bottom stays anchored.
    bool drawHabitat(lv_draw_ctx_t *ctx, const lv_area_t &bounds, HabitatSpecies species, int sway) const;
    bool drawBottomDweller(lv_draw_ctx_t *ctx, const lv_area_t &bounds,
                           BottomSpecies species, bool faces_right) const;

private:
    struct CachedSprite
    {
        uint8_t *pixels;
        uint16_t width;
        uint16_t height;

        texture::Sprite withFallback(const texture::Sprite &fallback) const
        {
            return pixels != nullptr ? texture::Sprite{pixels, width, height} : fallback;
        }
    };

    void drawBackdrop(lv_draw_ctx_t *ctx, const lv_area_t &area, const uint8_t *mask) const;
    static void loadOverride(fs::FS &storage, const char *path, const texture::Sprite &builtin,
                             CachedSprite &sprite, std::size_t &bytes_left);
    static void drawSprite(lv_draw_ctx_t *ctx, const lv_area_t &bounds, const texture::Sprite &sprite,
                           bool faces_right, int tail_shift, int sway, lv_opa_t opacity);

    uint8_t *water_ = nullptr;
    uint8_t *rock_mask_ = nullptr;
    CachedSprite fish_[static_cast<unsigned>(Species::Count)] = {};
    CachedSprite habitat_[texture::habitat_texture_count] = {};
};
}

#endif
