#ifndef AQUARIUM_MODEL_H
#define AQUARIUM_MODEL_H

#include <cstddef>
#include <cstdint>

namespace aquarium
{
constexpr int width = 240;
constexpr int height = 240;
constexpr unsigned fish_capacity = 10;
constexpr unsigned food_capacity = 12;

enum class Species : uint8_t
{
    NeonTetra,
    Goldfish,
    Angelfish,
    Count
};

struct SpeciesInfo
{
    const char *name;
    uint8_t adult_width;
    uint8_t adult_height;
    float maturity_seconds;
    float lifespan_seconds;
    float swim_speed;
    float digestion_seconds;
};

const SpeciesInfo &speciesInfo(Species species);

enum class FishLife : uint8_t
{
    Empty,
    Alive,
    Dying
};

constexpr float death_animation_seconds = 3.0f;

struct Fish
{
    float x;
    float y;
    float vx;
    float vy;
    float destination_x;
    float destination_y;
    float age_seconds;
    float growth_seconds;
    float lifespan_seconds;
    float breeding_cooldown;
    float dying_seconds;
    float fullness;
    float starvation_seconds;
    Species species;
    FishLife life;
    uint8_t meals_since_breeding;
    bool faces_right;

    float sizeFraction() const;
    int pixelWidth() const;
    int pixelHeight() const;
    bool canBreed() const;
};

struct Food
{
    float x;
    float y;
    float remaining_seconds;
};

class Tank
{
public:
    void reset(uint32_t seed);
    bool addFish(Species species);
    bool feed();
    bool update(float seconds);
    unsigned population() const;

    struct FishRecord
    {
        uint16_t age_tenths;
        uint16_t growth_tenths;
        uint16_t lifespan_tenths;
        uint16_t cooldown_tenths;
        Species species;
        uint8_t meals_since_breeding;
    };

    struct Save
    {
        uint16_t version;
        uint16_t count;
        FishRecord fish[fish_capacity];
        uint16_t fullness_thousandths[fish_capacity];
        uint16_t starvation_tenths[fish_capacity];
    };

    Save snapshot() const;
    bool restore(const Save &save, uint32_t seed, std::size_t stored_size = sizeof(Save));

    Fish fish[fish_capacity];
    Food food[food_capacity];

private:
    uint32_t random_state;
    float randomBetween(float minimum, float maximum);
    void clear(uint32_t seed);
    Fish *spawn(Species species, float x, float y);
    bool breed();
};

class ShakeDetector
{
public:
    bool sample(int16_t x, int16_t y, int16_t z, uint32_t now);

private:
    int16_t previous[3] = {};
    uint32_t sample_time = 0;
    uint32_t pulse_time = 0;
    uint32_t feed_time = 0;
    int8_t pulse_axis = -1;
    bool pulse_positive = false;
    bool has_sample = false;
    bool has_fed = false;
};
}

#endif
