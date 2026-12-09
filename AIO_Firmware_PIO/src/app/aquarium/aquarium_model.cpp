#include "aquarium_model.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace aquarium
{
namespace
{
constexpr float food_shelf = height - 8.0f;
constexpr float food_lifetime = 9.0f;
constexpr float growth_per_meal = 14.0f;
constexpr float fullness_per_meal = 0.44f;
constexpr float hungry_threshold = 0.50f;
constexpr float starvation_limit_seconds = 180.0f;
constexpr float breeding_interval = 105.0f;
constexpr uint8_t meals_to_breed = 2;
constexpr uint16_t save_version = 3;

const SpeciesInfo species_info[] = {
    {"Neon tetra", 26, 12, 120.0f, 15.0f * 60.0f, 38.0f, 145.0f},
    {"Goldfish", 42, 27, 180.0f, 23.0f * 60.0f, 29.0f, 180.0f},
    {"Angelfish", 55, 42, 250.0f, 32.0f * 60.0f, 24.0f, 220.0f},
};

float clamp(float value, float minimum, float maximum)
{
    return std::max(minimum, std::min(maximum, value));
}

struct SwimBounds
{
    int left, right, top, bottom;

    void keepInside(float &x, float &y) const
    {
        x = clamp(x, left, right);
        y = clamp(y, top, bottom);
    }
};

SwimBounds boundsFor(const Fish &fish)
{
    const int fish_width = fish.pixelWidth();
    const int fish_height = fish.pixelHeight();
    return {fish_width / 2, width - (fish_width + 1) / 2,
            fish_height / 2 + 1, height - (fish_height + 1) / 2 - 1};
}

uint16_t toTenths(float seconds)
{
    return static_cast<uint16_t>(seconds * 10.0f + 0.5f);
}
}

const SpeciesInfo &speciesInfo(Species species)
{
    return species_info[static_cast<unsigned>(species)];
}

float Fish::sizeFraction() const
{
    return 0.44f + 0.56f * std::min(1.0f, growth_seconds / speciesInfo(species).maturity_seconds);
}

int Fish::pixelWidth() const
{
    return static_cast<int>(speciesInfo(species).adult_width * sizeFraction() + 0.5f);
}

int Fish::pixelHeight() const
{
    return static_cast<int>(speciesInfo(species).adult_height * sizeFraction() + 0.5f);
}

bool Fish::canBreed() const
{
    return life == FishLife::Alive && breeding_cooldown <= 0.0f &&
           growth_seconds >= speciesInfo(species).maturity_seconds;
}

float Tank::randomBetween(float minimum, float maximum)
{
    random_state = random_state * 1664525u + 1013904223u;
    const float fraction = (random_state >> 16) / 65535.0f;
    return minimum + (maximum - minimum) * fraction;
}

void Tank::clear(uint32_t seed)
{
    random_state = seed;
    for (Fish &swimmer : fish)
    {
        swimmer = {};
    }
    for (Food &pellet : food)
    {
        pellet = {};
    }
}

Fish *Tank::spawn(Species species, float x, float y)
{
    Fish *slot = nullptr;
    for (Fish &swimmer : fish)
    {
        if (swimmer.life == FishLife::Empty)
        {
            slot = &swimmer;
            break;
        }
        if (slot == nullptr && swimmer.life == FishLife::Dying)
        {
            slot = &swimmer;
        }
    }
    if (slot == nullptr)
    {
        return nullptr;
    }

    *slot = {};
    slot->species = species;
    slot->life = FishLife::Alive;
    const SwimBounds bounds = boundsFor(*slot);
    bounds.keepInside(x, y);
    slot->x = x;
    slot->y = y;
    slot->faces_right = x < width / 2;
    slot->vx = slot->faces_right ? 15.0f : -15.0f;
    slot->destination_x = randomBetween(bounds.left, bounds.right);
    slot->destination_y = randomBetween(bounds.top, bounds.bottom);
    slot->lifespan_seconds = speciesInfo(species).lifespan_seconds * randomBetween(0.90f, 1.10f);
    slot->fullness = randomBetween(0.30f, 0.80f);
    return slot;
}

void Tank::reset(uint32_t seed)
{
    clear(seed);
    Fish *tetra = spawn(Species::NeonTetra, 48.0f, 53.0f);
    Fish *schoolmate = spawn(Species::NeonTetra, 102.0f, 84.0f);
    Fish *goldfish = spawn(Species::Goldfish, 181.0f, 123.0f);
    Fish *angelfish = spawn(Species::Angelfish, 126.0f, 166.0f);
    tetra->growth_seconds = 34.0f;
    schoolmate->growth_seconds = 28.0f;
    goldfish->growth_seconds = 63.0f;
    angelfish->growth_seconds = 80.0f;
    tetra->fullness = 0.26f;
    schoolmate->fullness = 0.72f;
    goldfish->fullness = 0.60f;
    angelfish->fullness = 0.83f;
}

bool Tank::addFish(Species species)
{
    return species < Species::Count &&
           spawn(species, randomBetween(54.0f, width - 54.0f), randomBetween(39.0f, 124.0f)) != nullptr;
}

unsigned Tank::population() const
{
    unsigned count = 0;
    for (const Fish &swimmer : fish)
    {
        if (swimmer.life == FishLife::Alive)
        {
            ++count;
        }
    }
    return count;
}

bool Tank::feed()
{
    unsigned spawned = 0;
    for (Food &pellet : food)
    {
        if (pellet.remaining_seconds <= 0.0f)
        {
            pellet = {randomBetween(20.0f, width - 20.0f), randomBetween(6.0f, 22.0f), food_lifetime};
            if (++spawned == 5)
            {
                break;
            }
        }
    }
    return spawned != 0;
}

bool Tank::breed()
{
    for (Fish &parent : fish)
    {
        if (!parent.canBreed() || parent.meals_since_breeding < meals_to_breed)
        {
            continue;
        }

        for (Fish &mate : fish)
        {
            if (&mate != &parent && mate.species == parent.species && mate.canBreed())
            {
                if (spawn(parent.species, parent.x - (parent.faces_right ? 14.0f : -14.0f), parent.y + 8.0f) == nullptr)
                {
                    return false;
                }
                parent.breeding_cooldown = mate.breeding_cooldown = breeding_interval;
                parent.meals_since_breeding = mate.meals_since_breeding = 0;
                return true;
            }
        }
    }
    return false;
}

bool Tank::update(float seconds)
{
    const float movement_time = std::min(seconds, 0.1f);
    bool population_changed = false;
    bool claimed[food_capacity] = {};
    for (Food &pellet : food)
    {
        if (pellet.remaining_seconds > 0.0f)
        {
            pellet.y = std::min(food_shelf, pellet.y + 19.0f * movement_time);
            pellet.remaining_seconds -= seconds;
        }
    }

    for (Fish &swimmer : fish)
    {
        if (swimmer.life == FishLife::Dying)
        {
            swimmer.dying_seconds -= seconds;
            swimmer.y += 11.0f * movement_time;
            boundsFor(swimmer).keepInside(swimmer.x, swimmer.y);
            if (swimmer.dying_seconds <= 0.0f)
            {
                swimmer = {};
            }
            continue;
        }
        if (swimmer.life != FishLife::Alive)
        {
            continue;
        }

        const SpeciesInfo &species = speciesInfo(swimmer.species);
        swimmer.age_seconds += seconds;
        const float time_until_empty = swimmer.fullness * species.digestion_seconds;
        swimmer.fullness = std::max(0.0f, swimmer.fullness - seconds / species.digestion_seconds);
        if (swimmer.fullness == 0.0f)
        {
            swimmer.starvation_seconds += std::max(0.0f, seconds - time_until_empty);
        }
        if (swimmer.age_seconds >= swimmer.lifespan_seconds ||
            swimmer.starvation_seconds >= starvation_limit_seconds)
        {
            swimmer.life = FishLife::Dying;
            swimmer.dying_seconds = death_animation_seconds;
            population_changed = true;
            continue;
        }

        swimmer.growth_seconds = std::min(species.maturity_seconds, swimmer.growth_seconds + seconds);
        swimmer.breeding_cooldown = std::max(0.0f, swimmer.breeding_cooldown - seconds);

        Food *target = nullptr;
        if (swimmer.fullness < hungry_threshold)
        {
            const float sight = 55.0f + 52.0f * (1.0f - swimmer.fullness);
            float nearest = sight * sight;
            for (unsigned index = 0; index < food_capacity; ++index)
            {
                Food &pellet = food[index];
                if (!claimed[index] && pellet.remaining_seconds > 0.0f)
                {
                    const float dx = pellet.x - swimmer.x;
                    const float dy = pellet.y - swimmer.y;
                    const float distance = dx * dx + dy * dy;
                    if (distance < nearest)
                    {
                        target = &pellet;
                        nearest = distance;
                    }
                }
            }
            if (target != nullptr)
            {
                claimed[target - food] = true;
            }
        }

        const SwimBounds bounds = boundsFor(swimmer);
        bounds.keepInside(swimmer.destination_x, swimmer.destination_y);
        float dx = swimmer.destination_x - swimmer.x;
        float dy = swimmer.destination_y - swimmer.y;
        if (target != nullptr)
        {
            float target_x = target->x;
            float target_y = target->y;
            bounds.keepInside(target_x, target_y);
            dx = target_x - swimmer.x;
            dy = target_y - swimmer.y;
        }
        else if (dx * dx + dy * dy < 5.0f * 5.0f)
        {
            swimmer.destination_x = randomBetween(bounds.left, bounds.right);
            swimmer.destination_y = randomBetween(bounds.top, bounds.bottom);
            dx = swimmer.destination_x - swimmer.x;
            dy = swimmer.destination_y - swimmer.y;
        }

        const float speed = species.swim_speed + (target != nullptr ? 35.0f : 0.0f);
        const float scale = speed / std::max(8.0f, std::sqrt(dx * dx + dy * dy));
        const float blend = 4.0f * movement_time;
        swimmer.vx += (dx * scale - swimmer.vx) * blend;
        swimmer.vy += (dy * scale - swimmer.vy) * blend;
        swimmer.x += swimmer.vx * movement_time;
        swimmer.y += swimmer.vy * movement_time;
        bounds.keepInside(swimmer.x, swimmer.y);
        if (std::abs(swimmer.vx) > 3.0f)
        {
            swimmer.faces_right = swimmer.vx > 0.0f;
        }

        if (target != nullptr)
        {
            const float food_dx = target->x - swimmer.x;
            const float food_dy = target->y - swimmer.y;
            const float reach = 9.0f + species.adult_width * swimmer.sizeFraction() * 0.18f;
            if (food_dx * food_dx + food_dy * food_dy <= reach * reach)
            {
                target->remaining_seconds = 0.0f;
                swimmer.growth_seconds = std::min(species.maturity_seconds, swimmer.growth_seconds + growth_per_meal);
                swimmer.fullness = std::min(1.0f, swimmer.fullness + fullness_per_meal);
                swimmer.starvation_seconds = 0.0f;
                swimmer.meals_since_breeding = std::min(meals_to_breed, uint8_t(swimmer.meals_since_breeding + 1));
                boundsFor(swimmer).keepInside(swimmer.x, swimmer.y);
            }
        }
    }
    return breed() || population_changed;
}

Tank::Save Tank::snapshot() const
{
    Save save = {};
    save.version = save_version;
    for (const Fish &swimmer : fish)
    {
        if (swimmer.life == FishLife::Alive)
        {
            const uint16_t lifetime = toTenths(swimmer.lifespan_seconds);
            const unsigned index = save.count++;
            save.fish[index] = {std::min(toTenths(swimmer.age_seconds), uint16_t(lifetime - 1)),
                               toTenths(swimmer.growth_seconds), lifetime,
                               toTenths(swimmer.breeding_cooldown), swimmer.species,
                               swimmer.meals_since_breeding};
            save.fullness_thousandths[index] = static_cast<uint16_t>(swimmer.fullness * 1000.0f + 0.5f);
            save.starvation_tenths[index] = std::min(toTenths(swimmer.starvation_seconds),
                                                   uint16_t(toTenths(starvation_limit_seconds) - 1));
        }
    }
    return save;
}

bool Tank::restore(const Save &save, uint32_t seed, std::size_t stored_size)
{
    const bool original = save.version == 1 && stored_size == offsetof(Save, fullness_thousandths);
    const bool fullness_only = save.version == 2 && stored_size == offsetof(Save, starvation_tenths);
    const bool current = save.version == save_version && stored_size == sizeof(Save);
    if ((!original && !fullness_only && !current) || save.count > fish_capacity)
    {
        return false;
    }
    for (unsigned index = 0; index < save.count; ++index)
    {
        const FishRecord &record = save.fish[index];
        if (record.species >= Species::Count || record.age_tenths >= record.lifespan_tenths ||
            record.meals_since_breeding > meals_to_breed || record.cooldown_tenths > toTenths(breeding_interval) ||
            (!original && save.fullness_thousandths[index] > 1000) ||
            (current && save.starvation_tenths[index] >= toTenths(starvation_limit_seconds)))
        {
            return false;
        }
        const SpeciesInfo &species = speciesInfo(record.species);
        if (record.growth_tenths > toTenths(species.maturity_seconds) ||
            record.lifespan_tenths < toTenths(species.lifespan_seconds * 0.90f) ||
            record.lifespan_tenths > toTenths(species.lifespan_seconds * 1.10f))
        {
            return false;
        }
    }

    clear(seed);
    for (unsigned index = 0; index < save.count; ++index)
    {
        const FishRecord &record = save.fish[index];
        Fish *swimmer = spawn(record.species, randomBetween(0, width - 1), randomBetween(0, height - 1));
        swimmer->age_seconds = record.age_tenths / 10.0f;
        swimmer->growth_seconds = record.growth_tenths / 10.0f;
        swimmer->lifespan_seconds = record.lifespan_tenths / 10.0f;
        swimmer->breeding_cooldown = record.cooldown_tenths / 10.0f;
        swimmer->meals_since_breeding = record.meals_since_breeding;
        if (!original)
        {
            swimmer->fullness = save.fullness_thousandths[index] / 1000.0f;
        }
        if (current && swimmer->fullness == 0.0f)
        {
            swimmer->starvation_seconds = save.starvation_tenths[index] / 10.0f;
        }
        boundsFor(*swimmer).keepInside(swimmer->x, swimmer->y);
    }
    return true;
}

bool ShakeDetector::sample(int16_t x, int16_t y, int16_t z, uint32_t now)
{
    constexpr int shake_threshold = 3200;
    constexpr uint32_t max_sample_gap_ms = 160;
    constexpr uint32_t reversal_window_ms = 280;
    constexpr uint32_t feeding_cooldown_ms = 1200;
    const int16_t current[3] = {x, y, z};
    int strongest_change = 0;
    int8_t axis = -1;
    for (int8_t index = 0; index < 3; ++index)
    {
        const int change = static_cast<int>(current[index]) - previous[index];
        previous[index] = current[index];
        if (std::abs(change) > std::abs(strongest_change))
        {
            strongest_change = change;
            axis = index;
        }
    }

    const bool continuous = has_sample && now - sample_time <= max_sample_gap_ms;
    has_sample = true;
    sample_time = now;
    if (!continuous || (has_fed && now - feed_time < feeding_cooldown_ms))
    {
        pulse_axis = -1;
        return false;
    }
    if (std::abs(strongest_change) < shake_threshold)
    {
        return false;
    }

    // A reversal on the same axis distinguishes a shake from a single tilt.
    const bool positive = strongest_change > 0;
    const bool reversed = pulse_axis == axis && pulse_positive != positive &&
                          now - pulse_time <= reversal_window_ms;
    pulse_axis = axis;
    pulse_time = now;
    pulse_positive = positive;
    if (reversed)
    {
        has_fed = true;
        feed_time = now;
        pulse_axis = -1;
    }
    return reversed;
}
}
