#ifndef AQUARIUM_REEF_OPENINGS_H
#define AQUARIUM_REEF_OPENINGS_H

#include "realistic_assets.h"

#include <algorithm>

namespace aquarium
{
inline void prepareReefOpenings(uint8_t *water, uint8_t *mask)
{
    if (water == nullptr || mask == nullptr)
    {
        return;
    }

    constexpr int scale = width / texture::water_side;
    const auto bit_at = [](int x) { return static_cast<uint8_t>(1u << (x % 8)); };
    const auto rock_at = [mask, bit_at](int x, int y) {
        return (mask[y * texture::mask_stride + x / 8] & bit_at(x)) != 0;
    };

    for (const auto &opening : reef_openings)
    {
        const int ix = opening.x / scale;
        const int iy = opening.y / scale;
        const int sample_span = opening.half_width / (scale * 2);
        if (!rock_at(ix, iy) || !rock_at(ix - sample_span, iy) || !rock_at(ix + sample_span, iy))
        {
            continue;
        }

        const int left = (opening.x - opening.half_width - 2) / scale;
        const int right = (opening.x + opening.half_width + 2) / scale;
        const int top = (opening.y - opening.half_height - 4) / scale;
        const int bottom = (opening.y + opening.half_height + 4) / scale;
        for (int y = top; y <= bottom; ++y)
        {
            for (int x = left; x <= right; ++x)
            {
                if (!rock_at(x, y))
                {
                    continue;
                }
                const float fx = (x * scale + scale / 2 - opening.x) / float(opening.half_width);
                const float fy = (y * scale + scale / 2 - opening.y) / float(opening.half_height) + fx * 0.23f;
                const float rough_edge = ((x * 13 + y * 7) % 5 - 2) * 0.032f;
                const float contour = fx * fx + fy * fy + rough_edge;
                if (contour >= 1.23f)
                {
                    continue;
                }
                auto *pixel = water + (y * texture::water_side + x) * 2;
                const uint16_t old = texture::readLe16(pixel);
                // Keep flecks of the underlying rock in the shadow and make the lip softer.
                const float floor_light = std::max(0.0f, fy - 0.28f) * 6.0f;
                const unsigned shade = static_cast<unsigned>(
                    std::max(0.0f, std::min(14.0f, (1.23f - contour) * 20.0f) - floor_light));
                const unsigned light = 16 - shade;
                const unsigned red = ((old >> 11) * light + 1 * shade) / 16;
                const unsigned green = (((old >> 5) & 63) * light + 3 * shade) / 16;
                const unsigned blue = ((old & 31) * light + 6 * shade) / 16;
                const uint16_t dark = static_cast<uint16_t>((red << 11) | (green << 5) | blue);
                pixel[0] = static_cast<uint8_t>(dark);
                pixel[1] = static_cast<uint8_t>(dark >> 8);
                if (contour < 0.86f)
                {
                    mask[y * texture::mask_stride + x / 8] &= static_cast<uint8_t>(~bit_at(x));
                }
            }
        }
    }
}
}

#endif
