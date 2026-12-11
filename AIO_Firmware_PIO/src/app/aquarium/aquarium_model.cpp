#include "aquarium_model.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>

namespace aquarium
{
namespace
{
constexpr float food_shelf = height - 4.0f;
constexpr float food_sink_speed = 19.0f;
constexpr float food_bottom_lifetime = 28.0f;
constexpr float clownfish_mouth_fraction = 0.39f;
constexpr float growth_per_meal = 14.0f;
constexpr float fullness_per_meal = 0.44f;
constexpr float hungry_threshold = 0.50f;
constexpr float donation_satiety = 0.78f;
constexpr float reef_refuge_seconds = 1.5f;
constexpr float underfed_threshold = 0.44f;
constexpr float forage_hunger = 0.30f;
constexpr float forage_relief = 6.0f;
constexpr float growth_per_graze = 4.0f;
constexpr float prey_fullness = 0.42f;
constexpr float recovery_delay = 52.0f;
constexpr float minimum_graze = 0.045f;
constexpr float bottom_algae_reserve = 0.82f;
constexpr float bottom_replacement_delay = 35.0f;
constexpr int bottom_left = 14;
constexpr int bottom_right = width - 14;
constexpr int bottom_edge = height - 3;
constexpr uint8_t meals_to_breed = 2;
constexpr uint16_t save_version = 7;

const SpeciesInfo species_info[] = {
    {u8"霓虹灯鱼", 26, 12, 120.0f, 15.0f * 60.0f, 38.0f, 145.0f, 105.0f, 195.0f, PelletsOnly, 0},
    {u8"金鱼", 42, 27, 180.0f, 23.0f * 60.0f, 29.0f, 180.0f, 115.0f, 310.0f, GrazeAlgae, 0},
    {u8"神仙鱼", 55, 42, 250.0f, 32.0f * 60.0f, 24.0f, 220.0f, 160.0f, 285.0f, HuntFish, 0.47f},
    {u8"黄尾蓝魔", 31, 15, 145.0f, 21.0f * 60.0f, 43.0f, 150.0f, 130.0f, 215.0f, GrazeAlgae, 0},
    {u8"黄一字吊", 51, 34, 235.0f, 34.0f * 60.0f, 32.0f, 205.0f, 170.0f, 340.0f, GrazeAlgae, 0},
    {u8"蓝吊", 61, 37, 270.0f, 37.0f * 60.0f, 36.0f, 225.0f, 190.0f, 355.0f, GrazeAlgae, 0},
    {u8"红雷达", 40, 19, 185.0f, 26.0f * 60.0f, 34.0f, 175.0f, 150.0f, 200.0f, PelletsOnly, 0},
    {u8"红鹦鹉", 45, 32, 220.0f, 32.0f * 60.0f, 29.0f, 200.0f, 165.0f, 290.0f, GrazeAlgae, 0},
    {u8"绿虎皮", 34, 23, 155.0f, 25.0f * 60.0f, 41.0f, 165.0f, 135.0f, 235.0f, GrazeAlgae, 0},
    {u8"紫草莓", 36, 16, 165.0f, 24.0f * 60.0f, 39.0f, 160.0f, 145.0f, 230.0f, PelletsOnly, 0},
    {u8"黑白小丑", 41, 25, 195.0f, 29.0f * 60.0f, 32.0f, 185.0f, 155.0f, 250.0f, GrazeAlgae, 0},
    {u8"银龙鱼", 68, 25, 285.0f, 39.0f * 60.0f, 27.0f, 230.0f, 205.0f, 375.0f, HuntFish, 0.56f},
    {u8"人字蝶鱼", 44, 30, 155.0f, 28.0f * 60.0f, 33.0f, 190.0f, 135.0f, 330.0f, GrazeAlgae | GrazeCoral, 0},
};
static_assert(sizeof(species_info) / sizeof(species_info[0]) == static_cast<unsigned>(Species::Count),
              "Each selectable fish needs species data");

constexpr HabitatInfo habitat_info[] = {
    {108, GrazeAlgae, 240.0f, 780.0f, 0.02f, 0.22f, 0.10f}, // 羽叶蕨藻
    {56, GrazeAlgae, 190.0f, 600.0f, 0.02f, 0.24f, 0.11f},  // 石莼
    {44, GrazeAlgae, 420.0f, 1020.0f, 0.02f, 0.14f, 0.065f}, // 仙掌藻
    {18, GrazeCoral, 335.0f, 1150.0f, 0.02f, 0.22f, 0.145f}, // 脉动软珊瑚
    {36, GrazeCoral, 570.0f, 1800.0f, 0.02f, 0.15f, 0.12f}, // 皮革软珊瑚
    {55, GrazeCoral, 640.0f, 2100.0f, 0.02f, 0.14f, 0.11f}, // 龙魂金火柴
};
static_assert(sizeof(habitat_info) / sizeof(habitat_info[0]) == static_cast<unsigned>(HabitatSpecies::Count),
              "Each habitat species needs growth and grazing data");

using Habitat = HabitatSpecies;
// Keep the original ten plant and two soft coral slots in their saved order.
constexpr HabitatPatch starter_habitat[] = {
    {Habitat::SeaLettuce, 9, 223, -3, 57, 0.66f, 0, false},
    {Habitat::FeatherCaulerpa, 21, 220, -10, 82, 0.62f, 0, false},
    {Habitat::FeatherCaulerpa, 30, 219, 8, 100, 0.70f, 0, false},
    {Habitat::SeaLettuce, 34, 223, 17, 100, 0.64f, 0, false},
    {Habitat::Halimeda, 46, 220, 3, 100, 0.60f, 0, false},
    {Habitat::SeaLettuce, 38, 233, -7, 57, 0.66f, 0, true},
    {Habitat::Halimeda, 84, 231, 4, 73, 0.64f, 0, true},
    {Habitat::Halimeda, 130, 183, -5, 73, 0.70f, 0, true},
    {Habitat::FeatherCaulerpa, 199, 211, -7, 48, 0.62f, 0, false},
    {Habitat::SeaLettuce, 223, 233, 5, 64, 0.67f, 0, true},
    {Habitat::LeatherCoral, 151, 148, 4, 100, 0.53f, 0, false},
    {Habitat::PulsingXenia, 63, 213, -6, 100, 0.59f, 0, true},
    {Habitat::DragonSoulTorch, 182, 204, 7, 100, 0.76f, 0, false},
};

static_assert(sizeof(starter_habitat) / sizeof(starter_habitat[0]) == habitat_count,
              "Each habitat patch needs a starter entry");

constexpr BottomSpeciesInfo bottom_species_info[] = {
    {23, 13, 10.0f, 150.0f, 1080.0f, 8.0f, 0.065f, true},  // 翡翠蟹
    {26, 14, 15.0f, 110.0f,  840.0f, 5.0f, 0.0f, true},    // 清洁虾
    {15, 11,  3.0f, 230.0f, 1620.0f, 13.0f, 0.045f, false}, // 马蹄螺
};
static_assert(sizeof(bottom_species_info) / sizeof(bottom_species_info[0]) == bottom_dweller_count,
              "Each bottom dweller needs a species entry");

struct BottomWaypoint
{
    uint8_t x;
    uint8_t y;
};

constexpr unsigned sand_waypoint_count = 4;
constexpr BottomWaypoint snail_sand_route[sand_waypoint_count] = {{37, 230}, {52, 221}, {89, 225}, {21, 234}};
constexpr BottomWaypoint bottom_homes[bottom_dweller_count] = {
    {88, 232}, {186, 228}, snail_sand_route[0],
};

constexpr float reef_sand_seconds[bottom_dweller_count] = {12.0f, 8.0f, 15.0f};
// Leave the original sand waypoint values (0-3) available to legacy saves.
constexpr uint8_t reef_entry_waypoint = 0x80;

// Feet follow the shared rock face of the realistic backdrop and the pixel reef at (58, 138).
// Each path starts and ends within the sand band. Short legs round the turns on the face.
constexpr BottomWaypoint crab_reef_route[] = {
    {127, 221}, {129, 211}, {135, 204}, {140, 197}, {143, 190},
    {149, 185}, {155, 184}, {161, 188}, {166, 193}, {169, 200},
    {169, 206}, {167, 212}, {163, 217}, {158, 220}, {154, 223},
};
constexpr BottomWaypoint shrimp_reef_route[] = {
    {184, 222}, {184, 211}, {185, 200}, {181, 189}, {174, 180},
    {164, 174}, {156, 168}, {152, 160}, {153, 154}, {158, 150},
    {164, 150}, {169, 155}, {168, 162}, {167, 167}, {169, 172},
    {175, 179}, {187, 187}, {196, 197}, {202, 209}, {199, 222},
};
constexpr BottomWaypoint snail_reef_route[] = {
    {94, 221}, {93, 215}, {95, 208}, {99, 201}, {105, 195},
    {112, 190}, {119, 186}, {125, 184}, {129, 185}, {131, 189},
    {130, 194}, {126, 200}, {120, 205}, {114, 210}, {109, 216},
    {106, 220},
};

struct BottomRoute
{
    const BottomWaypoint *points;
    unsigned count;

    template <std::size_t N>
    constexpr BottomRoute(const BottomWaypoint (&waypoints)[N]) : points(waypoints), count(N)
    {
        static_assert(N > 1 && N < 256 - reef_entry_waypoint, "Reef waypoints must fit in the save record");
    }
};

constexpr BottomRoute reef_routes[bottom_dweller_count] = {crab_reef_route, shrimp_reef_route, snail_reef_route};

float clamp(float value, float minimum, float maximum)
{
    return std::max(minimum, std::min(maximum, value));
}

void projectOntoReefLeg(const BottomRoute &route, unsigned leg_end, float &x, float &y)
{
    const auto &from = route.points[leg_end - 1];
    const auto &to = route.points[leg_end];
    const float dx = to.x - from.x;
    const float dy = to.y - from.y;
    const float fraction = clamp(((x - from.x) * dx + (y - from.y) * dy) / (dx * dx + dy * dy), 0.0f, 1.0f);
    x = from.x + fraction * dx;
    y = from.y + fraction * dy;
}

bool validBottomPosition(const BottomRoute &route, const Tank::BottomDwellerRecord &record)
{
    if (record.x_tenths < bottom_left * 10 || record.x_tenths > bottom_right * 10 ||
        record.feet_y_tenths > bottom_edge * 10)
    {
        return false;
    }
    if (record.waypoint < sand_waypoint_count || record.waypoint == reef_entry_waypoint)
    {
        return record.feet_y_tenths >= bottom_sand_y * 10;
    }
    if (record.waypoint < reef_entry_waypoint || record.waypoint >= reef_entry_waypoint + route.count)
    {
        return false;
    }

    const float x = record.x_tenths / 10.0f;
    const float y = record.feet_y_tenths / 10.0f;
    float projected_x = x;
    float projected_y = y;
    projectOntoReefLeg(route, record.waypoint - reef_entry_waypoint, projected_x, projected_y);
    const float dx = x - projected_x;
    const float dy = y - projected_y;
    // The saved coordinates are rounded independently to tenths of a pixel.
    return dx * dx + dy * dy <= 0.01f;
}

bool crawlToward(BottomDweller &animal, float target_x, float target_y, float step)
{
    const float dx = target_x - animal.x;
    const float dy = target_y - animal.feet_y;
    const float distance = std::sqrt(dx * dx + dy * dy);
    if (std::abs(dx) > 0.5f)
    {
        animal.faces_right = dx > 0.0f;
    }
    if (distance > step)
    {
        const float travel = step / distance;
        animal.x += travel * dx;
        animal.feet_y += travel * dy;
        animal.moving = true;
        return false;
    }

    animal.x = target_x;
    animal.feet_y = target_y;
    animal.moving = distance > 0.001f;
    return true;
}

struct SwimBounds
{
    int left, right, top, bottom;

    void keepInside(float &x, float &y) const
    {
        x = clamp(x, left, right);
        y = clamp(y, top, bottom);
    }

    bool canReach(float x, float y, float reach_squared) const
    {
        const float dx = x - clamp(x, left, right);
        const float dy = y - clamp(y, top, bottom);
        return dx * dx + dy * dy <= reach_squared;
    }
};

SwimBounds boundsFor(const Fish &fish)
{
    const int fish_width = fish.pixelWidth();
    const int fish_height = fish.pixelHeight();
    return {fish_width / 2, width - (fish_width + 1) / 2,
            fish_height / 2 + 1, height - (fish_height + 1) / 2 - 1};
}

enum class Steering
{
    Cruise,
    Forage,
    Waypoint,
    Escape
};

bool escaping(const Fish &fish)
{
    return fish.activity == FishActivity::Dart || fish.activity == FishActivity::Hide;
}

float distanceSquared(float dx, float dy)
{
    return dx * dx + dy * dy;
}

bool near(const Fish &fish, float x, float y, float radius)
{
    return distanceSquared(fish.x - x, fish.y - y) <= radius * radius;
}

float swimTargetX(const Fish &fish, const SwimBounds &bounds, float dx, float dy, Steering steering)
{
    const float climb = std::abs(dy);
    const float rise = std::min(1.0f, climb / 160.0f);
    const bool foraging = steering == Steering::Forage;
    const bool directed = steering == Steering::Waypoint || steering == Steering::Escape;
    const float slope = directed ? 0.85f :
        foraging ? 0.46f + 0.54f * rise * rise : 0.24f + 0.56f * rise * rise;
    const float run = climb / slope;
    if (std::abs(dx) >= run)
    {
        return dx;
    }

    // Use a broad turn to gain height when the target is almost directly above or below.
    const float turn_band = directed ? 3.0f : (foraging ? 8.0f : 13.0f) + std::min(12.0f, climb * 0.08f);
    bool right = std::abs(dx) > turn_band ? dx > 0.0f : fish.steering_right;
    const float turn_room = 4.0f + std::abs(fish.vx) * 0.18f;
    if (fish.x - bounds.left < turn_room)
    {
        right = true;
    }
    else if (bounds.right - fish.x < turn_room)
    {
        right = false;
    }
    return right ? run : -run;
}

void moveFish(Fish &fish, const SwimBounds &bounds, float x, float y, float speed, float seconds, Steering steering)
{
    bounds.keepInside(x, y);
    const float dy = y - fish.y;
    const float dx = swimTargetX(fish, bounds, x - fish.x, dy, steering);
    const float braking_distance = steering == Steering::Waypoint ? 15.0f : 8.0f;
    const float scale = speed / std::max(braking_distance, std::sqrt(distanceSquared(dx, dy)));
    const float lateral_speed = std::abs(dx * scale);
    const bool fleeing = steering == Steering::Escape;
    fish.turn_hold_seconds = std::max(0.0f, fish.turn_hold_seconds - seconds);
    bool turn_right = fish.steering_right;
    if (fish.x <= bounds.left + 3.0f)
    {
        turn_right = true;
    }
    else if (fish.x >= bounds.right - 3.0f)
    {
        turn_right = false;
    }
    else if ((fleeing || fish.turn_hold_seconds == 0.0f) && lateral_speed > 2.0f)
    {
        turn_right = dx > 0.0f;
    }
    if (turn_right != fish.steering_right)
    {
        // Let a reversal finish before accepting another unless the fish is escaping.
        fish.steering_right = turn_right;
        fish.turn_hold_seconds = 1.10f;
    }

    const float target_vx = fish.steering_right ? lateral_speed : -lateral_speed;
    const float lateral_response = fleeing ? 9.0f : fish.steering_right == fish.faces_right ? 4.0f : 2.2f;
    fish.vx += (target_vx - fish.vx) * lateral_response * seconds;
    fish.vy += (dy * scale - fish.vy) * (4.0f * seconds);
    const float previous_x = fish.x;
    const float previous_y = fish.y;
    fish.x = clamp(previous_x + fish.vx * seconds, bounds.left, bounds.right);
    const float horizontal_travel = fish.x - previous_x;
    const float rise_limit = std::abs(horizontal_travel); // Equal horizontal and vertical travel is 45 degrees.
    const float target_y = clamp(previous_y + fish.vy * seconds, bounds.top, bounds.bottom);
    fish.y = previous_y + clamp(target_y - previous_y, -rise_limit, rise_limit);
    // Round toward the previous position if float rounding would exceed the rise limit.
    if (std::abs(fish.y - previous_y) > rise_limit)
    {
        fish.y = ::nextafterf(fish.y, previous_y);
    }
    fish.vx = horizontal_travel / seconds;
    fish.vy = clamp((fish.y - previous_y) / seconds, -std::abs(fish.vx), std::abs(fish.vx));
    if (std::abs(fish.vx) > 3.0f)
    {
        fish.faces_right = fish.vx > 0.0f;
    }
}

constexpr BottomWaypoint reef_passage[] = {
    {reef_openings[0].x - reef_openings[0].half_width - 15, reef_openings[0].y + 8},
    {reef_openings[0].x, reef_openings[0].y},
    {reef_openings[1].x, reef_openings[1].y},
    {reef_openings[1].x + reef_openings[1].half_width + 12, reef_openings[1].y - 9},
};

BottomWaypoint closestShelter(const Fish &fish)
{
    // Shelter is beneath the openings so a fish can disappear behind the rock face.
    constexpr BottomWaypoint left = {reef_openings[0].x, reef_openings[0].y + reef_openings[0].half_height + 4};
    constexpr BottomWaypoint right = {reef_openings[1].x, reef_openings[1].y + reef_openings[1].half_height + 4};
    return distanceSquared(fish.x - left.x, fish.y - left.y) < distanceSquared(fish.x - right.x, fish.y - right.y)
        ? left : right;
}

bool leadsPlay(FishActivity activity)
{
    return activity == FishActivity::PlayLead || activity == FishActivity::PlayHide;
}

bool approachAnemone(Fish &fish, const SwimBounds &bounds, float speed, float seconds)
{
    const float nose_offset = fish.pixelWidth() * clownfish_mouth_fraction;
    const float contact_x = anemone_x - nose_offset;
    const float staging_x = contact_x - 22.0f;
    if (fish.activity_step == 0)
    {
        // Approach from the open side of the anemone so the fish brings its mouth to the disk.
        if ((fish.x <= contact_x - 9.0f && std::abs(fish.y - anemone_y) <= 5.0f) ||
            near(fish, staging_x, anemone_y, 5.0f))
        {
            fish.activity_step = 1;
        }
        else
        {
            moveFish(fish, bounds, staging_x, anemone_y, speed, seconds, Steering::Waypoint);
            return false;
        }
    }
    moveFish(fish, bounds, contact_x + 2.0f, anemone_y, speed * 0.70f, seconds, Steering::Waypoint);
    return fish.faces_right && near(fish, contact_x, anemone_y, 5.0f);
}

uint16_t toTenths(float seconds)
{
    return static_cast<uint16_t>(seconds * 10.0f + 0.5f);
}

uint16_t toThousandths(float growth)
{
    return static_cast<uint16_t>(growth * 1000.0f + 0.5f);
}
}

const SpeciesInfo &speciesInfo(Species species)
{
    return species_info[static_cast<unsigned>(species)];
}

const HabitatInfo &habitatInfo(HabitatSpecies species)
{
    return habitat_info[static_cast<unsigned>(species)];
}

bool HabitatPatch::rootOnly() const
{
    return growth < habitatInfo(species).remnant + minimum_graze;
}

int HabitatPatch::segments() const
{
    return std::max(1, static_cast<int>(habitatInfo(species).adult_height * size_percent *
                                         growth / (100 * seaweed_segment_height) + 0.5f));
}

int HabitatPatch::tipX() const
{
    return x + static_cast<int>(lean * growth);
}

int HabitatPatch::tipY() const
{
    const auto &info = habitatInfo(species);
    return base_y - (info.food_kind == GrazeCoral
                         ? static_cast<int>(info.adult_height * growth)
                         : (segments() - 1) * seaweed_segment_height);
}

const BottomSpeciesInfo &bottomSpeciesInfo(BottomSpecies species)
{
    return bottom_species_info[static_cast<unsigned>(species)];
}

bool BottomDweller::visible() const
{
    return age_seconds < bottomSpeciesInfo(species).lifespan_seconds;
}

float BottomDweller::sizeFraction() const
{
    return 0.72f + 0.28f * std::min(1.0f, age_seconds / bottomSpeciesInfo(species).maturity_seconds);
}

int BottomDweller::pixelWidth() const
{
    return static_cast<int>(bottomSpeciesInfo(species).adult_width * sizeFraction() + 0.5f);
}

int BottomDweller::pixelHeight() const
{
    return static_cast<int>(bottomSpeciesInfo(species).adult_height * sizeFraction() + 0.5f);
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
    const auto &info = speciesInfo(species);
    return life == FishLife::Alive && breeding_cooldown <= 0.0f &&
           growth_seconds >= info.maturity_seconds &&
           fullness >= 0.26f && starvation_seconds < info.starvation_tolerance * 0.70f;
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
    recruitment_seconds = 0.0f;
    anemone_feed_seconds = 0.0f;
    for (Fish &swimmer : fish)
    {
        swimmer = {};
    }
    for (Food &pellet : food)
    {
        pellet = {};
    }
    std::copy_n(starter_habitat, habitat_count, habitat);
    for (unsigned index = 0; index < bottom_dweller_count; ++index)
    {
        startBottomDweller(index, bottom_species_info[index].maturity_seconds * 0.60f);
    }
}

void Tank::startBottomDweller(unsigned index, float age_seconds)
{
    BottomDweller &animal = bottom_dwellers[index];
    const BottomWaypoint &home = bottom_homes[index];
    animal = {};
    animal.species = static_cast<BottomSpecies>(index);
    animal.x = animal.roam_x = home.x;
    animal.feet_y = animal.roam_y = home.y;
    animal.age_seconds = age_seconds;
    animal.reef_wait_seconds = reef_sand_seconds[index] * 0.5f;
    animal.waypoint = 1;
    animal.faces_right = true;
}

void Tank::chooseCruiseDestination(Fish &fish)
{
    const SwimBounds bounds = boundsFor(fish);
    const float room_ahead = fish.steering_right ? bounds.right - fish.x : fish.x - bounds.left;
    const bool right = room_ahead >= 70.0f ? fish.steering_right : !fish.steering_right;
    const float room = right ? bounds.right - fish.x : fish.x - bounds.left;
    const float span = randomBetween(room * 0.66f, room);
    fish.destination_x = fish.x + (right ? span : -span);
    // Give deep fish a gentle climb while leaving both directions available.
    const float depth = (fish.y - bounds.top) / (bounds.bottom - bounds.top);
    const float bias = 0.32f * std::max(0.0f, depth - 0.42f);
    const float slope = randomBetween(-0.30f, 0.30f - bias);
    fish.destination_y = clamp(fish.y + span * slope, bounds.top, bounds.bottom);
}

void Tank::resumeCruise(Fish &swimmer)
{
    const bool leaving_habitat = swimmer.layer != FishLayer::OpenWater ||
        (swimmer.activity == FishActivity::PlayChase && swimmer.y > 156.0f);
    swimmer.activity = FishActivity::Cruise;
    swimmer.activity_step = 0;
    swimmer.layer = FishLayer::OpenWater;
    swimmer.activity_seconds = randomBetween(4.0f, 8.0f);
    chooseCruiseDestination(swimmer);
    if (leaving_habitat && !swimmer.carrying_food)
    {
        // Take an ascending leg away from the reef before returning to free cruising.
        const float run = std::abs(swimmer.destination_x - swimmer.x);
        swimmer.destination_y = std::min(swimmer.destination_y, swimmer.y - run * 0.55f);
        swimmer.activity_step = 1;
    }
}

void Tank::chooseActivity(Fish &swimmer)
{
    swimmer.activity_step = 0;
    const bool clownfish = swimmer.species == Species::BlackClownfish;
    const float choice = randomBetween(0.0f, 1.0f);
    if (clownfish && choice < 0.63f)
    {
        swimmer.activity = FishActivity::VisitAnemone;
        swimmer.activity_seconds = 13.0f;
        return;
    }

    const float habitat_chance = clownfish ? 0.82f : 0.21f;
    if (choice < habitat_chance)
    {
        const unsigned index = std::min(coral_count - 1, static_cast<unsigned>(randomBetween(0.0f, coral_count)));
        const auto &coral = habitat[seaweed_count + index];
        if (!coral.rootOnly() && randomBetween(0.0f, 1.0f) < 0.72f)
        {
            swimmer.activity = FishActivity::VisitCoral;
            swimmer.destination_x = (coral.tipX() + coral.x) * 0.5f + randomBetween(-6.0f, 6.0f);
            swimmer.destination_y = coral.base_y + (coral.tipY() - coral.base_y) * 0.45f;
            swimmer.activity_seconds = 11.0f;
        }
        else
        {
            swimmer.activity = FishActivity::PassReef;
            swimmer.route_right = swimmer.x < (reef_openings[0].x + reef_openings[1].x) * 0.5f;
            swimmer.activity_seconds = 15.0f;
        }
        return;
    }

    const float open_water_choice = (choice - habitat_chance) / (1.0f - habitat_chance);
    if (open_water_choice < 0.34f)
    {
        swimmer.activity = FishActivity::Rest;
        swimmer.activity_seconds = randomBetween(1.7f, 3.6f);
    }
    else if (open_water_choice < 0.64f)
    {
        swimmer.activity = FishActivity::Sprint;
        swimmer.activity_seconds = randomBetween(0.75f, 1.4f);
    }
    else
    {
        Fish *mate = nullptr;
        float nearest = 90.0f * 90.0f;
        for (Fish &candidate : fish)
        {
            if (&candidate == &swimmer || candidate.life != FishLife::Alive ||
                candidate.activity != FishActivity::Cruise || candidate.was_foraging ||
                candidate.carrying_food || candidate.fullness < forage_hunger)
            {
                continue;
            }
            const float distance = distanceSquared(candidate.x - swimmer.x, candidate.y - swimmer.y);
            if (distance < nearest)
            {
                mate = &candidate;
                nearest = distance;
            }
        }

        if (mate != nullptr && swimmer.fullness >= forage_hunger)
        {
            const BottomWaypoint shelter = closestShelter(*mate);
            const bool hide = near(*mate, shelter.x, shelter.y, 78.0f) && randomBetween(0.0f, 1.0f) < 0.55f;
            swimmer.activity = FishActivity::PlayChase;
            swimmer.playmate_index = static_cast<uint8_t>(mate - fish);
            mate->activity = hide ? FishActivity::PlayHide : FishActivity::PlayLead;
            mate->activity_step = 0;
            mate->playmate_index = static_cast<uint8_t>(&swimmer - fish);
            swimmer.activity_seconds = mate->activity_seconds = hide ? 8.5f : randomBetween(3.5f, 5.5f);
            if (hide)
            {
                mate->destination_x = shelter.x;
                mate->destination_y = shelter.y;
            }
        }
        else
        {
            resumeCruise(swimmer);
        }
    }
}

bool Tank::startle(Fish &prey, const Fish &hunter)
{
    if (prey.startle_cooldown > 0.0f || !near(prey, hunter.x, hunter.y, 40.0f))
    {
        return false;
    }

    prey.startle_cooldown = randomBetween(9.0f, 13.0f);
    prey.activity_step = 0;
    prey.was_foraging = false;
    const BottomWaypoint shelter = closestShelter(prey);
    if (near(prey, shelter.x, shelter.y, 32.0f) &&
        (near(prey, shelter.x, shelter.y, 8.0f) || randomBetween(0.0f, 1.0f) < 0.70f))
    {
        prey.activity = FishActivity::Hide;
        prey.destination_x = shelter.x;
        prey.destination_y = shelter.y;
        if (near(prey, shelter.x, shelter.y, 8.0f))
        {
            prey.activity_step = 1;
            prey.layer = FishLayer::BehindReef;
            prey.activity_seconds = reef_refuge_seconds;
        }
        else
        {
            prey.activity_seconds = 1.3f;
        }
    }
    else
    {
        const SwimBounds bounds = boundsFor(prey);
        const float span = randomBetween(28.0f, 43.0f);
        bool right = prey.x > hunter.x;
        if ((right ? bounds.right - prey.x : prey.x - bounds.left) < span)
        {
            right = !right;
        }
        const float rise = randomBetween(7.0f, 16.0f);
        prey.destination_x = prey.x + (right ? span : -span);
        prey.destination_y = prey.y + (prey.y < hunter.y ? -rise : rise);
        bounds.keepInside(prey.destination_x, prey.destination_y);
        prey.activity = FishActivity::Dart;
        prey.layer = FishLayer::OpenWater;
        prey.activity_seconds = 0.95f;
    }
    return true;
}

void Tank::swimNormally(Fish &swimmer, float seconds)
{
    swimmer.activity_seconds = std::max(0.0f, swimmer.activity_seconds - seconds);
    if (swimmer.activity_seconds == 0.0f)
    {
        if (swimmer.activity == FishActivity::Cruise)
        {
            chooseActivity(swimmer);
        }
        else
        {
            resumeCruise(swimmer);
        }
    }

    if (swimmer.activity == FishActivity::PlayChase || leadsPlay(swimmer.activity))
    {
        const Fish &mate = fish[swimmer.playmate_index];
        const bool playing = swimmer.activity == FishActivity::PlayChase ? leadsPlay(mate.activity) :
            mate.activity == FishActivity::PlayChase;
        if (mate.life != FishLife::Alive || mate.playmate_index != &swimmer - fish || !playing)
        {
            resumeCruise(swimmer);
        }
    }

    const SwimBounds bounds = boundsFor(swimmer);
    const float speed = speciesInfo(swimmer.species).swim_speed;
    float x = swimmer.destination_x;
    float y = swimmer.destination_y;
    switch (swimmer.activity)
    {
    case FishActivity::Rest:
        moveFish(swimmer, bounds, swimmer.x, swimmer.y, 0.0f, seconds, Steering::Cruise);
        return;
    case FishActivity::PassReef:
    {
        constexpr unsigned count = sizeof(reef_passage) / sizeof(reef_passage[0]);
        const unsigned index = swimmer.route_right ? swimmer.activity_step : count - 1 - swimmer.activity_step;
        const auto &point = reef_passage[index];
        moveFish(swimmer, bounds, point.x, point.y, speed, seconds, Steering::Waypoint);
        if (near(swimmer, point.x, point.y, 5.0f))
        {
            if (++swimmer.activity_step == count)
            {
                resumeCruise(swimmer);
            }
            else
            {
                swimmer.layer = FishLayer::BehindReef;
                swimmer.activity_seconds = 6.0f;
            }
        }
        return;
    }
    case FishActivity::VisitCoral:
        bounds.keepInside(x, y);
        moveFish(swimmer, bounds, x, y, speed * (swimmer.activity_step == 0 ? 1.0f : 0.22f),
                 seconds, Steering::Waypoint);
        if (swimmer.activity_step == 0 && near(swimmer, x, y, 7.0f))
        {
            swimmer.layer = FishLayer::BehindCoral;
            swimmer.activity_step = 1;
            swimmer.activity_seconds = randomBetween(4.0f, 6.0f);
        }
        return;
    case FishActivity::VisitAnemone:
        if (swimmer.activity_step < 2)
        {
            if (approachAnemone(swimmer, bounds, speed, seconds))
            {
                swimmer.layer = FishLayer::BehindCoral;
                swimmer.activity_step = 2;
                swimmer.activity_seconds = randomBetween(12.0f, 18.0f);
            }
        }
        else
        {
            const float nose_offset = swimmer.pixelWidth() * clownfish_mouth_fraction;
            const float hover = std::sin(swimmer.activity_seconds * 1.8f) * 3.0f;
            moveFish(swimmer, bounds, anemone_x - nose_offset + hover, anemone_y, speed * 0.16f,
                     seconds, Steering::Waypoint);
        }
        return;
    case FishActivity::PlayChase:
    {
        const Fish &mate = fish[swimmer.playmate_index];
        const float gap = (mate.pixelWidth() + swimmer.pixelWidth()) * 0.32f + 6.0f;
        const float offset = mate.faces_right ? -gap : gap;
        moveFish(swimmer, bounds, mate.x + offset, mate.y - 5.0f, speed * 1.18f, seconds, Steering::Waypoint);
        return;
    }
    case FishActivity::PlayHide:
    case FishActivity::Hide:
        if (swimmer.activity_step == 0)
        {
            const bool fleeing = swimmer.activity == FishActivity::Hide;
            moveFish(swimmer, bounds, x, y, fleeing ? speed + 35.0f : speed,
                     seconds, fleeing ? Steering::Escape : Steering::Waypoint);
            if (near(swimmer, x, y, 7.0f))
            {
                swimmer.layer = FishLayer::BehindReef;
                swimmer.activity_step = 1;
                swimmer.activity_seconds = fleeing ? reef_refuge_seconds : randomBetween(1.2f, 2.1f);
            }
        }
        else
        {
            moveFish(swimmer, bounds, x, y, 0.0f, seconds, Steering::Waypoint);
        }
        return;
    case FishActivity::Dart:
        moveFish(swimmer, bounds, x, y, speed + 38.0f, seconds, Steering::Escape);
        if (near(swimmer, x, y, 5.0f))
        {
            resumeCruise(swimmer);
        }
        return;
    case FishActivity::Cruise:
    case FishActivity::Sprint:
    case FishActivity::PlayLead:
        bounds.keepInside(swimmer.destination_x, swimmer.destination_y);
        if (near(swimmer, swimmer.destination_x, swimmer.destination_y, 5.0f))
        {
            chooseCruiseDestination(swimmer);
            swimmer.activity_step = 0;
        }
        const float multiplier = swimmer.activity == FishActivity::Sprint ? 1.8f : 1.0f;
        const Steering steering = swimmer.activity_step == 1 ? Steering::Waypoint : Steering::Cruise;
        moveFish(swimmer, bounds, swimmer.destination_x, swimmer.destination_y, speed * multiplier, seconds, steering);
        return;
    }
}

Fish *Tank::spawn(Species species, float x, float y, bool replace_dying)
{
    Fish *slot = nullptr;
    for (Fish &swimmer : fish)
    {
        if (swimmer.life == FishLife::Empty)
        {
            slot = &swimmer;
            break;
        }
        if (replace_dying && slot == nullptr && swimmer.life == FishLife::Dying)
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
    slot->steering_right = slot->faces_right = x < width / 2;
    slot->vx = slot->faces_right ? 15.0f : -15.0f;
    chooseCruiseDestination(*slot);
    slot->activity_seconds = randomBetween(2.0f, 9.0f);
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

void Tank::resetWithRandomFish(uint32_t seed)
{
    clear(seed);
    constexpr unsigned starter_count = 4;
    constexpr unsigned species_count = static_cast<unsigned>(Species::Count);
    static_assert(starter_count <= species_count && starter_count <= fish_capacity,
                  "The tank needs room for distinct starter fish");
    Species available[species_count];
    for (unsigned index = 0; index < species_count; ++index)
    {
        available[index] = static_cast<Species>(index);
    }
    for (unsigned count = 0; count < starter_count; ++count)
    {
        const unsigned remaining = species_count - count;
        const unsigned index = std::min(remaining - 1, static_cast<unsigned>(randomBetween(0, remaining)));
        const Species species = available[index];
        available[index] = available[remaining - 1];
        const float x = randomBetween(37.0f, width - 37.0f);
        const float y = randomBetween(40.0f, height - 62.0f);
        Fish *fish = spawn(species, x, y);
        fish->growth_seconds = speciesInfo(species).maturity_seconds * randomBetween(0.20f, 0.36f);
    }
}

bool Tank::addFish(Species species)
{
    return species < Species::Count &&
           spawn(species, randomBetween(54.0f, width - 54.0f), randomBetween(39.0f, 124.0f), true) != nullptr;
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
    bool offer_to_anemone = false;
    for (const Fish &swimmer : fish)
    {
        if (swimmer.carrying_food)
        {
            offer_to_anemone = false;
            break;
        }
        if (swimmer.life == FishLife::Alive && swimmer.species == Species::BlackClownfish &&
            swimmer.fullness >= donation_satiety)
        {
            offer_to_anemone = true;
        }
    }

    unsigned spawned = 0;
    for (Food &pellet : food)
    {
        if (pellet.remaining_seconds <= 0.0f)
        {
            if (spawned == 0)
            {
                for (Food &old_pellet : food)
                {
                    old_pellet.anemone_offer = false;
                }
            }
            pellet = {randomBetween(20.0f, width - 20.0f), randomBetween(6.0f, 22.0f),
                      food_bottom_lifetime, offer_to_anemone};
            if (++spawned == 5)
            {
                break;
            }
        }
    }
    return spawned != 0;
}

bool Tank::breed(float nursery_cover)
{
    if (nursery_cover < 0.57f)
    {
        return false;
    }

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
                parent.breeding_cooldown = mate.breeding_cooldown = speciesInfo(parent.species).breeding_interval;
                parent.meals_since_breeding = mate.meals_since_breeding = 0;
                return true;
            }
        }
    }
    return false;
}

bool Tank::recruit(float seconds, float algae_cover, float coral_cover)
{
    if (population() > 1 || algae_cover < 0.78f || coral_cover < 0.68f)
    {
        recruitment_seconds = 0.0f;
        return false;
    }
    recruitment_seconds += seconds;
    if (recruitment_seconds < recovery_delay)
    {
        return false;
    }

    // A protected nursery in the reef supplies a pair of fry after the habitat recovers.
    recruitment_seconds = 0.0f;
    spawn(Species::ThreadfinButterflyfish, randomBetween(58.0f, 78.0f), 179.0f);
    spawn(Species::ThreadfinButterflyfish, randomBetween(99.0f, 123.0f), 153.0f);
    return true;
}

void Tank::updateBottomDwellers(float seconds, const bool *claimed)
{
    constexpr float forage_radius = 64.0f;
    constexpr float reef_graze_radius = 4.0f;
    for (unsigned index = 0; index < bottom_dweller_count; ++index)
    {
        BottomDweller &animal = bottom_dwellers[index];
        const auto &info = bottomSpeciesInfo(animal.species);
        animal.age_seconds += seconds;
        animal.moving = false;
        if (!animal.visible())
        {
            if (animal.age_seconds >= info.lifespan_seconds + bottom_replacement_delay)
            {
                startBottomDweller(index, 0.0f);
            }
            continue;
        }

        animal.forage_cooldown = std::max(0.0f, animal.forage_cooldown - seconds);
        const auto &route = reef_routes[index];
        const bool follows_reef_route = animal.waypoint >= reef_entry_waypoint;
        const bool climbing = animal.waypoint > reef_entry_waypoint;
        float target_x;
        float target_y;
        if (follows_reef_route)
        {
            const auto &waypoint = route.points[animal.waypoint - reef_entry_waypoint];
            target_x = waypoint.x;
            target_y = waypoint.y;
        }
        else
        {
            animal.reef_wait_seconds = std::max(0.0f, animal.reef_wait_seconds - seconds);
            const bool is_snail = animal.species == BottomSpecies::TrochusSnail;
            const auto &waypoint = snail_sand_route[animal.waypoint];
            target_x = is_snail ? waypoint.x : animal.roam_x;
            target_y = is_snail ? waypoint.y : animal.roam_y;
        }

        Food *crumb = nullptr;
        HabitatPatch *algae = nullptr;
        // Finish the climb through its sand exit before taking a pellet detour.
        if (!climbing && animal.forage_cooldown == 0.0f && info.eats_pellets)
        {
            float nearest = forage_radius * forage_radius;
            for (unsigned pellet_index = 0; pellet_index < food_capacity; ++pellet_index)
            {
                Food &pellet = food[pellet_index];
                const float dx = pellet.x - animal.x;
                const float dy = bottom_edge - animal.feet_y;
                const float distance = dx * dx + dy * dy;
                if (!claimed[pellet_index] && pellet.remaining_seconds > 0.0f && pellet.y >= food_shelf &&
                    distance < nearest)
                {
                    nearest = distance;
                    crumb = &pellet;
                    target_x = clamp(pellet.x, bottom_left, bottom_right);
                    target_y = bottom_edge;
                }
            }
        }
        if (animal.forage_cooldown == 0.0f && crumb == nullptr && info.algae_bite > 0.0f)
        {
            const float radius = climbing ? reef_graze_radius : forage_radius;
            float nearest = radius * radius;
            for (unsigned patch_index = 0; patch_index < seaweed_count; ++patch_index)
            {
                HabitatPatch &patch = habitat[patch_index];
                const bool reef_patch = patch.base_y < bottom_sand_y - 5;
                if (reef_patch != climbing || patch.growth < bottom_algae_reserve + info.algae_bite)
                {
                    continue;
                }
                const float x = clamp(patch.x, bottom_left, bottom_right);
                const float y = climbing ? patch.base_y + 2 : clamp(patch.base_y + 2, bottom_sand_y, bottom_edge);
                const float dx = x - animal.x;
                const float dy = y - animal.feet_y;
                const float distance = dx * dx + dy * dy;
                if (distance < nearest)
                {
                    nearest = distance;
                    algae = &patch;
                    // Reef algae are grazed within reach of the route.
                    if (!climbing)
                    {
                        target_x = x;
                        target_y = y;
                    }
                }
            }
        }

        const bool arrived = crawlToward(animal, target_x, target_y, info.speed * seconds);
        if (arrived && crumb != nullptr)
        {
            crumb->remaining_seconds = 0.0f;
            animal.forage_cooldown = info.forage_interval;
            continue;
        }
        if (algae != nullptr && (climbing || arrived))
        {
            algae->growth = std::max(bottom_algae_reserve, algae->growth - info.algae_bite);
            animal.forage_cooldown = info.forage_interval;
            if (!climbing)
            {
                continue;
            }
        }
        if (!arrived)
        {
            continue;
        }

        if (follows_reef_route)
        {
            if (++animal.waypoint == reef_entry_waypoint + route.count)
            {
                // Resume the sand circuit near the reef.
                animal.waypoint = 2;
                animal.reef_wait_seconds = reef_sand_seconds[index];
                animal.roam_x = animal.x;
                animal.roam_y = animal.feet_y;
            }
        }
        else if (animal.reef_wait_seconds == 0.0f)
        {
            animal.waypoint = reef_entry_waypoint;
        }
        else if (animal.species == BottomSpecies::TrochusSnail)
        {
            animal.waypoint = (animal.waypoint + 1) % sand_waypoint_count;
        }
        else
        {
            constexpr float min_stride = 20.0f;
            constexpr float max_stride = 60.0f;
            bool go_right = randomBetween(0.0f, 1.0f) < 0.5f;
            if (animal.x < bottom_left + min_stride)
            {
                go_right = true;
            }
            else if (animal.x > bottom_right - min_stride)
            {
                go_right = false;
            }
            const float room = go_right ? bottom_right - animal.x : animal.x - bottom_left;
            const float stride = randomBetween(min_stride, std::min(room, max_stride));
            animal.roam_x = animal.x + (go_right ? stride : -stride);
            animal.roam_y = randomBetween(bottom_sand_y, bottom_edge);
        }
    }
}

bool Tank::update(float seconds)
{
    if (seconds <= 0.0f || !std::isfinite(seconds))
    {
        return false;
    }
    // A delayed frame should advance movement and hunger on the same clock.
    const float elapsed = std::min(seconds, 60.0f);
    const unsigned steps = static_cast<unsigned>(std::ceil(elapsed / 0.1f));
    const float step = elapsed / steps;
    bool changed = false;
    for (unsigned index = 0; index < steps; ++index)
    {
        changed |= updateStep(step);
    }
    return changed;
}

bool Tank::updateStep(float seconds)
{
    bool population_changed = false;
    bool donor_targeted = false;
    anemone_feed_seconds = std::max(0.0f, anemone_feed_seconds - seconds);
    bool claimed[food_capacity] = {};
    for (Food &pellet : food)
    {
        if (pellet.remaining_seconds > 0.0f)
        {
            if (pellet.y < food_shelf)
            {
                pellet.y = std::min(food_shelf, pellet.y + food_sink_speed * seconds);
            }
            else
            {
                pellet.remaining_seconds = std::max(0.0f, pellet.remaining_seconds - seconds);
            }
        }
    }
    const float habitat_growth_multiplier = population() <= 1 ? 1.85f : 1.0f;
    for (HabitatPatch &patch : habitat)
    {
        const auto &info = habitatInfo(patch.species);
        patch.growth = std::min(1.0f, patch.growth + seconds * habitat_growth_multiplier / info.growth_seconds);
        patch.age_seconds += seconds;
        if (patch.age_seconds >= info.renewal_seconds)
        {
            patch.age_seconds = std::fmod(patch.age_seconds, info.renewal_seconds);
            patch.growth = std::min(0.55f, patch.growth);
        }
    }

    for (Fish &swimmer : fish)
    {
        if (swimmer.life == FishLife::Dying)
        {
            swimmer.dying_seconds -= seconds;
            swimmer.y += 11.0f * seconds;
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
        const float time_well_fed = std::max(0.0f, swimmer.fullness - underfed_threshold) * species.digestion_seconds;
        swimmer.fullness = std::max(0.0f, swimmer.fullness - seconds / species.digestion_seconds);
        swimmer.starvation_seconds += std::max(0.0f, seconds - time_well_fed);
        if (swimmer.age_seconds >= swimmer.lifespan_seconds ||
            swimmer.starvation_seconds >= species.starvation_tolerance)
        {
            swimmer.life = FishLife::Dying;
            swimmer.dying_seconds = death_animation_seconds;
            swimmer.vx = swimmer.vy = 0.0f;
            swimmer.layer = FishLayer::OpenWater;
            swimmer.carrying_food = false;
            population_changed = true;
            continue;
        }

        swimmer.growth_seconds = std::min(species.maturity_seconds, swimmer.growth_seconds + seconds);
        swimmer.breeding_cooldown = std::max(0.0f, swimmer.breeding_cooldown - seconds);
        swimmer.startle_cooldown = std::max(0.0f, swimmer.startle_cooldown - seconds);
        if (escaping(swimmer))
        {
            swimNormally(swimmer, seconds);
            continue;
        }

        const SwimBounds bounds = boundsFor(swimmer);
        if (swimmer.carrying_food)
        {
            if (approachAnemone(swimmer, bounds, species.swim_speed + 12.0f, seconds))
            {
                swimmer.carrying_food = false;
                anemone_feed_seconds = anemone_feed_duration_seconds;
                swimmer.activity = FishActivity::VisitAnemone;
                swimmer.activity_step = 2;
                swimmer.layer = FishLayer::BehindCoral;
                swimmer.activity_seconds = randomBetween(2.5f, 4.5f);
            }
            continue;
        }
        const float reach = 9.0f + species.adult_width * swimmer.sizeFraction() * 0.18f;
        const float reach_squared = reach * reach;
        const bool hungry = swimmer.fullness < hungry_threshold;
        const bool can_offer = swimmer.fullness >= donation_satiety && swimmer.species == Species::BlackClownfish &&
            !donor_targeted && anemone_feed_seconds == 0.0f;
        Food *target = nullptr;
        if (hungry || can_offer)
        {
            const float sight = hungry ? 55.0f + 52.0f * (1.0f - swimmer.fullness) : 135.0f;
            float nearest = sight * sight;
            for (unsigned index = 0; index < food_capacity; ++index)
            {
                Food &pellet = food[index];
                if (!claimed[index] && pellet.remaining_seconds > 0.0f && (hungry || pellet.anemone_offer))
                {
                    const float distance = distanceSquared(pellet.x - swimmer.x, pellet.y - swimmer.y);
                    if (distance < nearest && bounds.canReach(pellet.x, pellet.y, reach_squared))
                    {
                        target = &pellet;
                        nearest = distance;
                    }
                }
            }
            if (target != nullptr)
            {
                if (hungry)
                {
                    claimed[target - food] = true;
                }
                else
                {
                    donor_targeted = true;
                }
            }
        }

        Fish *prey = nullptr;
        if (target == nullptr && swimmer.fullness < forage_hunger && (species.diet & HuntFish))
        {
            const float max_preys_width = swimmer.pixelWidth() * species.prey_width_ratio;
            float nearest = 112.0f * 112.0f;
            for (Fish &candidate : fish)
            {
                if (candidate.life == FishLife::Alive && candidate.species != swimmer.species &&
                    candidate.pixelWidth() <= max_preys_width)
                {
                    const float dx = candidate.x - swimmer.x;
                    const float dy = candidate.y - swimmer.y;
                    const float distance = dx * dx + dy * dy;
                    if (distance < nearest && bounds.canReach(candidate.x, candidate.y, reach_squared))
                    {
                        prey = &candidate;
                        nearest = distance;
                    }
                }
            }
        }

        HabitatPatch *graze_target = nullptr;
        if (target == nullptr && prey == nullptr && swimmer.fullness < forage_hunger &&
            (species.diet & (GrazeAlgae | GrazeCoral)))
        {
            float nearest = std::numeric_limits<float>::max();
            for (HabitatPatch &patch : habitat)
            {
                const auto &info = habitatInfo(patch.species);
                if ((species.diet & info.food_kind) && !patch.rootOnly())
                {
                    const float x = patch.tipX();
                    const float y = patch.tipY();
                    const float dx = x - swimmer.x;
                    const float dy = y - swimmer.y;
                    const float portion = std::min(1.0f, (patch.growth - info.remnant) / info.bite);
                    const float distance = (dx * dx + dy * dy) / (info.fullness_per_bite * portion);
                    if (distance < nearest && bounds.canReach(x, y, reach_squared))
                    {
                        graze_target = &patch;
                        nearest = distance;
                    }
                }
            }
        }

        if (target == nullptr && prey == nullptr && graze_target == nullptr)
        {
            if (swimmer.was_foraging)
            {
                resumeCruise(swimmer);
                swimmer.was_foraging = false;
            }
            swimNormally(swimmer, seconds);
            continue;
        }

        const bool prey_startled = prey != nullptr && startle(*prey, swimmer);
        const float meal_x = target != nullptr ? target->x : prey != nullptr ? prey->x : graze_target->tipX();
        const float meal_y = target != nullptr ? target->y : prey != nullptr ? prey->y : graze_target->tipY();
        swimmer.activity = FishActivity::Cruise;
        swimmer.activity_step = 0;
        swimmer.layer = FishLayer::OpenWater;
        swimmer.was_foraging = true;
        moveFish(swimmer, bounds, meal_x, meal_y, species.swim_speed + 35.0f, seconds, Steering::Forage);
        if (!near(swimmer, meal_x, meal_y, reach))
        {
            continue;
        }

        if (target != nullptr && can_offer)
        {
            target->remaining_seconds = 0.0f;
            swimmer.carrying_food = true;
            swimmer.was_foraging = false;
            // The whole feeding offers one pellet. The other pellets stay available for meals.
            for (Food &pellet : food)
            {
                pellet.anemone_offer = false;
            }
            continue;
        }
        if (prey != nullptr && (prey_startled || (prey->activity == FishActivity::Hide && prey->activity_step == 1)))
        {
            // A hunter can wait at a hiding place and strike once the fish comes out.
            continue;
        }

        float meal_growth = growth_per_meal;
        float meal_fullness = fullness_per_meal;
        bool substantial_meal = true;
        if (target != nullptr)
        {
            target->remaining_seconds = 0.0f;
            swimmer.starvation_seconds = 0.0f;
        }
        else if (prey != nullptr)
        {
            *prey = {};
            population_changed = true;
            meal_fullness = prey_fullness;
            swimmer.starvation_seconds = 0.0f;
        }
        else
        {
            const auto &info = habitatInfo(graze_target->species);
            const float bite = std::min(info.bite, graze_target->growth - info.remnant);
            const float portion = bite / info.bite;
            graze_target->growth = std::max(info.remnant, graze_target->growth - bite);
            meal_growth = growth_per_graze * portion;
            meal_fullness = info.fullness_per_bite * portion;
            swimmer.starvation_seconds = std::max(0.0f, swimmer.starvation_seconds - forage_relief * portion);
            substantial_meal = portion >= 0.5f;
        }
        if (substantial_meal)
        {
            swimmer.meals_since_breeding = std::min(meals_to_breed, uint8_t(swimmer.meals_since_breeding + 1));
        }
        swimmer.growth_seconds = std::min(species.maturity_seconds, swimmer.growth_seconds + meal_growth);
        swimmer.fullness = std::min(1.0f, swimmer.fullness + meal_fullness);
    }
    updateBottomDwellers(seconds, claimed);
    float algae_cover = 0.0f;
    float coral_cover = 0.0f;
    for (unsigned index = 0; index < seaweed_count; ++index)
    {
        algae_cover += habitat[index].growth / seaweed_count;
    }
    for (unsigned index = seaweed_count; index < habitat_count; ++index)
    {
        coral_cover += habitat[index].growth / coral_count;
    }
    const bool born = breed(algae_cover * 0.70f + coral_cover * 0.30f);
    const bool recruited = recruit(seconds, algae_cover, coral_cover);
    return born || recruited || population_changed;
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
            save.fullness_thousandths[index] = toThousandths(swimmer.fullness);
            save.starvation_tenths[index] = std::min(toTenths(swimmer.starvation_seconds),
                uint16_t(toTenths(speciesInfo(swimmer.species).starvation_tolerance) - 1));
        }
    }
    for (unsigned index = 0; index < seaweed_count; ++index)
    {
        save.seaweed_growth_thousandths[index] = toThousandths(habitat[index].growth);
    }
    for (unsigned index = 0; index < soft_coral_count; ++index)
    {
        save.coral_growth_thousandths[index] = toThousandths(habitat[seaweed_count + index].growth);
    }
    for (unsigned index = 0; index < torch_coral_index; ++index)
    {
        save.habitat_age_seconds[index] = static_cast<uint16_t>(habitat[index].age_seconds);
    }
    save.recruitment_tenths = std::min(toTenths(recruitment_seconds), uint16_t(toTenths(recovery_delay) - 1));
    for (unsigned index = 0; index < bottom_dweller_count; ++index)
    {
        const auto &animal = bottom_dwellers[index];
        const auto &info = bottomSpeciesInfo(animal.species);
        const float age_limit = info.lifespan_seconds + (animal.visible() ? 0.0f : bottom_replacement_delay);
        save.bottom_dwellers[index] = {
            std::min(toTenths(animal.age_seconds), uint16_t(toTenths(age_limit) - 1)),
            toTenths(animal.x), toTenths(animal.feet_y), toTenths(animal.forage_cooldown),
            animal.waypoint, uint8_t(animal.faces_right)};
    }
    const auto &torch = habitat[torch_coral_index];
    save.torch_growth_thousandths = toThousandths(torch.growth);
    save.torch_age_seconds = static_cast<uint16_t>(torch.age_seconds);
    return save;
}

bool Tank::restore(const Save &save, uint32_t seed, std::size_t stored_size)
{
    const bool original = save.version == 1 && stored_size == offsetof(Save, fullness_thousandths);
    const bool fullness_only = save.version == 2 && stored_size == offsetof(Save, starvation_tenths);
    const bool starvation_only = save.version == 3 && stored_size == offsetof(Save, seaweed_growth_thousandths);
    const bool plants_only = save.version == 4 && stored_size == offsetof(Save, coral_growth_thousandths);
    const bool habitat_only = save.version == 5 && stored_size == offsetof(Save, bottom_dwellers);
    const bool has_torch_coral = save.version == save_version && stored_size == sizeof(Save);
    const bool has_bottom_dwellers = has_torch_coral ||
        (save.version == 6 && stored_size == offsetof(Save, torch_growth_thousandths));
    const bool has_coral = habitat_only || has_bottom_dwellers;
    const bool has_starvation = starvation_only || plants_only || has_coral;
    if ((!original && !fullness_only && !has_starvation) || save.count > fish_capacity)
    {
        return false;
    }
    for (unsigned index = 0; index < save.count; ++index)
    {
        const FishRecord &record = save.fish[index];
        if (record.species >= Species::Count || record.age_tenths >= record.lifespan_tenths ||
            record.meals_since_breeding > meals_to_breed ||
            (!original && save.fullness_thousandths[index] > 1000))
        {
            return false;
        }
        if (!has_coral && record.species >= Species::ThreadfinButterflyfish)
        {
            return false;
        }
        const SpeciesInfo &species = speciesInfo(record.species);
        if (record.growth_tenths > toTenths(species.maturity_seconds) ||
            record.cooldown_tenths > toTenths(species.breeding_interval) ||
            record.lifespan_tenths < toTenths(species.lifespan_seconds * 0.90f) ||
            record.lifespan_tenths > toTenths(species.lifespan_seconds * 1.10f) ||
            (has_starvation && save.starvation_tenths[index] >= toTenths(species.starvation_tolerance)))
        {
            return false;
        }
    }
    if (plants_only || has_coral)
    {
        for (unsigned index = 0; index < seaweed_count; ++index)
        {
            const auto &info = habitatInfo(starter_habitat[index].species);
            const uint16_t growth = save.seaweed_growth_thousandths[index];
            if (growth < toThousandths(info.remnant) || growth > 1000)
            {
                return false;
            }
        }
    }
    if (has_coral)
    {
        for (unsigned index = 0; index < soft_coral_count; ++index)
        {
            const auto &info = habitatInfo(starter_habitat[seaweed_count + index].species);
            const uint16_t growth = save.coral_growth_thousandths[index];
            if (growth < toThousandths(info.remnant) || growth > 1000)
            {
                return false;
            }
        }
        for (unsigned index = 0; index < torch_coral_index; ++index)
        {
            if (save.habitat_age_seconds[index] >= habitatInfo(starter_habitat[index].species).renewal_seconds)
            {
                return false;
            }
        }
        if (save.recruitment_tenths >= toTenths(recovery_delay))
        {
            return false;
        }
    }
    if (has_bottom_dwellers)
    {
        for (unsigned index = 0; index < bottom_dweller_count; ++index)
        {
            const auto &record = save.bottom_dwellers[index];
            const auto &info = bottom_species_info[index];
            if (record.age_tenths >= toTenths(info.lifespan_seconds + bottom_replacement_delay) ||
                record.forage_cooldown_tenths > toTenths(info.forage_interval) || record.faces_right > 1 ||
                (save.version == 6 && record.waypoint >= sand_waypoint_count) ||
                !validBottomPosition(reef_routes[index], record))
            {
                return false;
            }
        }
    }

    if (has_torch_coral)
    {
        const auto &info = habitatInfo(HabitatSpecies::DragonSoulTorch);
        if (save.torch_growth_thousandths < toThousandths(info.remnant) ||
            save.torch_growth_thousandths > 1000 || save.torch_age_seconds >= info.renewal_seconds)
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
        if (has_starvation)
        {
            swimmer->starvation_seconds = save.starvation_tenths[index] / 10.0f;
        }
        boundsFor(*swimmer).keepInside(swimmer->x, swimmer->y);
    }
    if (plants_only || has_coral)
    {
        for (unsigned index = 0; index < seaweed_count; ++index)
        {
            habitat[index].growth = save.seaweed_growth_thousandths[index] / 1000.0f;
        }
    }
    if (has_coral)
    {
        for (unsigned index = 0; index < soft_coral_count; ++index)
        {
            habitat[seaweed_count + index].growth = save.coral_growth_thousandths[index] / 1000.0f;
        }
        for (unsigned index = 0; index < torch_coral_index; ++index)
        {
            habitat[index].age_seconds = save.habitat_age_seconds[index];
        }
        recruitment_seconds = save.recruitment_tenths / 10.0f;
    }
    if (has_torch_coral)
    {
        auto &torch = habitat[torch_coral_index];
        torch.growth = save.torch_growth_thousandths / 1000.0f;
        torch.age_seconds = save.torch_age_seconds;
    }
    if (has_bottom_dwellers)
    {
        for (unsigned index = 0; index < bottom_dweller_count; ++index)
        {
            const auto &record = save.bottom_dwellers[index];
            auto &animal = bottom_dwellers[index];
            animal.age_seconds = record.age_tenths / 10.0f;
            animal.x = record.x_tenths / 10.0f;
            animal.feet_y = record.feet_y_tenths / 10.0f;
            animal.forage_cooldown = record.forage_cooldown_tenths / 10.0f;
            animal.waypoint = record.waypoint;
            if (animal.waypoint > reef_entry_waypoint)
            {
                projectOntoReefLeg(reef_routes[index], animal.waypoint - reef_entry_waypoint,
                                   animal.x, animal.feet_y);
            }
            // Choose the next random sand destination from the restored position.
            animal.roam_x = animal.x;
            animal.roam_y = animal.feet_y;
            animal.faces_right = record.faces_right != 0;
        }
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
