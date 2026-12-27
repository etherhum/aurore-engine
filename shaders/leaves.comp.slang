// leaves.comp.slang - the life of the leaves around the camera (ADR-0056 Decisions 1, 2 and 5). A leaf
// hangs in a crown, falls and turns in the wind, lies on what the ground map shows below it, rises
// in a gust or beside a character that walks past, and after a while begins again. A leaf keeps its slot and draws its chances from the
// slot and its count of lives, so the same clock gives the same leaves.
//
// None appears in view: a leaf grows in its crown, and one that the camera leaves behind grows where
// it comes back, near the end of the range.
import layouts.cover;
import layouts.leaves;
#include "cover.slang"
#include "particle_motion.slang"
#include "wind.slang"

struct PassResources {
    StructuredBuffer<LeafParams> params; // one record
    StructuredBuffer<LeafCrown> crowns;  // LeafParams::crown_count
    RWStructuredBuffer<Leaf> leaves;
    StructuredBuffer<CoverParams> cover; // one record
    Texture2D<float> ground_map;           // the map from above without the plants
};

ParameterBlock<PassResources> pass;

static const float kRange = 20.0;     // m around the camera; the map holds it
static const float kRimStart = 15.0;  // from here on a leaf gets smaller
static const float kLeafLength = 0.08; // m, the mean
static const float kFallSpeed = 1.3;  // m/s
static const float kAirTurbulence = 0.35; // m/s
// Near the ground the wind has this part of its speed (scene_renderer::kParticleWindShare).
static const float kGroundWindShare = 0.4;
// A lying leaf rises where that wind is faster than its own limit between these (m/s).
static const float kRiseWindMin = 2.4;
static const float kRiseWindMax = 7.4;
// The feet of a character lift what lies this far from its side (m), if it goes faster than the
// leaf's own limit between these (m/s).
static const float kFeetReach = 0.35;
static const float kFeetSpeedMin = 0.4;
static const float kFeetSpeedMax = 3.0;
static const float kFeetPushMax = 6.0; // m/s, however fast it goes
// The ground map has the character too. This much wider than its radius, up to this height over its
// feet, a leaf takes the ground to be at its feet.
static const float kBodyMargin = 0.2;
static const float kBodyHeight = 2.5;
static const float kRestLift = 0.005; // m, of a lying leaf over the ground
static const float kSteepNormal = 0.6; // no leaf lies on anything steeper
static const float kLyingSecondsMin = 20.0;
static const float kLyingSecondsMax = 60.0;
static const float kWaitingSeconds = 6.0;
static const float kFadeSeconds = 1.5; // a leaf that has lain long enough shrinks
static const float kUnderSeconds = 1.0; // one that flies under a roof or into a wall is gone then
static const float kArriveSeconds = 2.0; // one that comes back near the end of the range grows
// Leaves lie as far from the trunk as this many half widths of the crown.
static const float kLitterReach = 1.3;

// The chances of one life of a slot.
struct Chance {
    uint hash;
    [mutating] float next() {
        hash = wind_pcg_hash(hash);
        return float(hash >> 8u) * (1.0 / 16777216.0);
    }
};

Chance chances(uint slot, uint lives) {
    Chance chance;
    chance.hash = wind_pcg_hash(wind_pcg_hash(slot ^ 0x5BD1E995u) ^ lives);
    return chance;
}

// The first chance of a life.
float first_chance(uint slot, uint lives) {
    Chance chance = chances(slot, lives);
    return chance.next();
}

// Quaternions: xyz the axis, w the real part.
float3 turned(float4 q, float3 v) {
    return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v);
}
float4 after(float4 second, float4 first) {
    return float4(second.w * first.xyz + first.w * second.xyz + cross(second.xyz, first.xyz),
                  second.w * first.w - dot(second.xyz, first.xyz));
}
float4 turn(float3 axis, float angle) {
    return float4(axis * sin(0.5 * angle), cos(0.5 * angle));
}
// The shortest turn from one direction to another, about `side` if they are opposite.
float4 turn_between(float3 from, float3 to, float3 side) {
    const float along = dot(from, to);
    return along < -0.999 ? float4(side, 0.0) : normalize(float4(cross(from, to), 1.0 + along));
}

struct Ground {
    float height;
    float3 normal;
};

Ground ground_at(float2 place) {
    const CoverParams cover = pass.cover[0];
    const float texel = 1.0 / (cover.inverse_extent * float(cover.size));
    const float2 at = ((place - cover.center) * cover.inverse_extent + 0.5) * float(cover.size) - 0.5;
    const int2 cell = int2(floor(at));
    const float2 f = at - floor(at);
    float heights[4];
    float lowest = 1.0e9;
    float highest = -1.0e9;
    for (int i = 0; i < 4; ++i) {
        const int2 corner = clamp(cell + int2(i & 1, i >> 1), 0, int(cover.size) - 1);
        heights[i] = cover.top - cover.depth_range * pass.ground_map.Load(int3(corner, 0));
        lowest = min(lowest, heights[i]);
        highest = max(highest, heights[i]);
    }
    Ground ground;
    if (highest - lowest > 3.0 * texel) {
        // The edge of something: one of its sides, not a slope between them.
        ground.height = cover_height(cover, pass.ground_map, place);
        ground.normal = float3(0.0, 1.0, 0.0);
        return ground;
    }
    const float near = lerp(heights[0], heights[1], f.x);
    const float far = lerp(heights[2], heights[3], f.x);
    const float slope_x = lerp(heights[1] - heights[0], heights[3] - heights[2], f.y) / texel;
    const float slope_z = (far - near) / texel;
    ground.height = lerp(near, far, f.y);
    ground.normal = normalize(float3(-slope_x, 1.0, -slope_z));
    return ground;
}

bool in_character(LeafParams params, float3 position) {
    return params.feet_radius > 0.0 &&
           distance(position.xz, params.feet.xz) < params.feet_radius + kBodyMargin &&
           abs(position.y - params.feet.y) < kBodyHeight;
}

// The ground for a leaf that moves to `position`.
Ground ground_below(LeafParams params, float3 position) {
    Ground ground = ground_at(position.xz);
    if (in_character(params, position) && ground.height > params.feet.y + 0.3) {
        ground.height = params.feet.y;
        ground.normal = float3(0.0, 1.0, 0.0);
    }
    return ground;
}

bool holds_leaves(Ground ground) {
    const CoverParams cover = pass.cover[0];
    return ground.normal.y >= kSteepNormal && ground.height > cover.top - cover.depth_range + 1.0;
}

// The wind that moves the leaves at a place, in m/s.
float3 ground_wind(LeafParams params, float3 position) {
    const float3 wind = float3(params.wind.x, 0.0, params.wind.z);
    return wind * (kGroundWindShare * wind_gust(position, float4(params.wind, params.gustiness),
                                                params.time));
}

LeafCrown any_crown(LeafParams params, float chance) {
    uint index = 0;
    while (index + 1 < params.crown_count && pass.crowns[index].share < chance) {
        ++index;
    }
    return pass.crowns[index];
}

float away(LeafParams params, float3 position) {
    return length(position.xz - params.camera_position.xz);
}

// Too far away, or so far down that there may be no ground below it.
bool is_lost(LeafParams params, float3 position) {
    return away(params, position) > kRange ||
           position.y < params.camera_position.y - 2.0 * kRange;
}

void wait(inout Leaf leaf, float seconds) {
    leaf.state = kLeafWaiting;
    leaf.left = seconds;
    leaf.size = 0.0;
    leaf.velocity = float3(0.0, 0.0, 0.0);
    leaf.lift = 0.0;
}

void take_off(inout Leaf leaf, float lift) {
    leaf.state = kLeafFlying;
    leaf.left = 0.0;
    leaf.age = 0.0;
    leaf.lift = lift;
}

void lie(inout Leaf leaf, float seconds) {
    leaf.state = kLeafLying;
    leaf.left = seconds;
    leaf.age = 0.0;
    leaf.lift = 0.0;
    leaf.velocity = float3(0.0, 0.0, 0.0);
}

// Puts a leaf where the ones of a crown lie, no nearer to the camera than `nearest`, or lets it wait.
void lie_near_crown(inout Leaf leaf, LeafParams params, uint slot, float nearest) {
    for (uint attempt = 0; attempt < 6 && params.crown_count > 0; ++attempt) {
        ++leaf.lives;
        Chance chance = chances(slot, leaf.lives);
        const LeafCrown crown = any_crown(params, chance.next());
        const float angle = kParticleTwoPi * chance.next();
        const float reach = kLitterReach * crown.half_width * sqrt(chance.next());
        float3 place = crown.center + reach * float3(cos(angle), 0.0, sin(angle));
        const float fall = max(crown.center.y - ground_at(place.xz).height, 0.0) / kFallSpeed;
        place += float3(params.wind.x, 0.0, params.wind.z) *
                 (kGroundWindShare * chance.next() * fall);
        const Ground ground = ground_at(place.xz);
        const float distance = away(params, place);
        if (distance < nearest || distance > kRange || !holds_leaves(ground)) {
            continue;
        }
        place.y = ground.height + kRestLift;
        leaf.position = place;
        leaf.rotation = after(turn_between(float3(0.0, 0.0, 1.0), ground.normal,
                                           float3(1.0, 0.0, 0.0)),
                              turn(float3(0.0, 0.0, 1.0), kParticleTwoPi * chance.next()));
        lie(leaf, kLyingSecondsMax * chance.next());
        return;
    }
    wait(leaf, kWaitingSeconds * first_chance(slot, leaf.lives));
}

// A place in the lower shell of a crown.
bool hang_in_crown(inout Leaf leaf, LeafParams params, uint slot) {
    ++leaf.lives;
    if (slot >= params.births || params.crown_count == 0) {
        return false;
    }
    Chance chance = chances(slot, leaf.lives);
    const LeafCrown crown = any_crown(params, chance.next());
    const float angle = kParticleTwoPi * chance.next();
    const float up = lerp(-0.8, 0.5, chance.next());
    const float out = sqrt(1.0 - up * up) * lerp(0.5, 0.9, chance.next());
    const float3 place =
        crown.center + float3(cos(angle) * out * crown.half_width, up * crown.half_height,
                              sin(angle) * out * crown.half_width);
    if (away(params, place) > kRange || place.y < ground_at(place.xz).height + 0.2) {
        return false;
    }
    leaf.position = place;
    leaf.velocity = float3(0.0, 0.0, 0.0);
    leaf.rotation = normalize(float4(chance.next() - 0.5, chance.next() - 0.5, chance.next() - 0.5,
                                     chance.next() - 0.5) + float4(0.0, 0.0, 0.0, 1.0e-3));
    leaf.state = kLeafHanging;
    leaf.left = 1.0;
    leaf.age = 0.0;
    leaf.lift = 0.0;
    return true;
}

void fly(inout Leaf leaf, LeafParams params, uint slot) {
    const float step = params.time_step;
    Chance chance = chances(slot, 0); // of the leaf, the same in all its lives
    const float phase = leaf.age * kParticleTwoPi * lerp(0.45, 0.9, chance.next());
    const float heading = kParticleTwoPi * chance.next();
    const float3 side = float3(cos(heading), 0.0, sin(heading));
    const float3 wind = ground_wind(params, leaf.position);

    // It swings from side to side, fastest in the middle, where it also falls fastest.
    float3 aim = wind + kAirTurbulence * particle_turbulence(leaf.position, 2.0 * kRange, params.time);
    aim += side * (0.7 * cos(phase));
    aim.y += 0.35 * cos(2.0 * phase) - kFallSpeed * lerp(0.75, 1.25, chance.next());
    aim.y += leaf.lift * (kFallSpeed + 0.7 * length(wind));
    leaf.velocity = lerp(aim, leaf.velocity, exp(-step / 0.25));
    leaf.lift = max(leaf.lift - step / 1.2, 0.0);
    leaf.age += step;

    const float3 spin_axis = normalize(float3(chance.next(), chance.next(), chance.next()) - 0.499);
    const float3 rate = cross(float3(0.0, 1.0, 0.0), side) * (2.5 * cos(phase)) +
                        spin_axis * (lerp(1.0, 3.0, chance.next()) + 0.6 * length(wind));
    const float speed = length(rate);
    leaf.rotation = normalize(after(turn(rate / max(speed, 1.0e-4), speed * step), leaf.rotation));

    const float3 to = leaf.position + leaf.velocity * step;
    const float rise = max(2.0 * length(to - leaf.position), 0.1); // of a slope that it may meet
    const Ground ground = ground_below(params, to);
    leaf.position = to;
    if (leaf.left > 0.0 || ground.height - to.y > rise) {
        // Under a roof or in a wall: the map from above cannot tell which, nor what is below. It
        // goes on and shrinks, so that none gather along the edge.
        leaf.left = (leaf.left > 0.0 ? leaf.left : kUnderSeconds) - step;
        if (leaf.left <= 0.0) {
            wait(leaf, kWaitingSeconds * chance.next());
        }
        return;
    }
    if (to.y > ground.height + kRestLift) {
        return;
    }
    leaf.position.y = ground.height + kRestLift;
    if (ground.normal.y < kSteepNormal) {
        leaf.position += ground.normal * 0.03; // it slides off
        leaf.velocity = float3(ground.normal.x, 0.0, ground.normal.z) * 0.5;
        return;
    }
    ++leaf.lives;
    Chance landed = chances(slot, leaf.lives);
    lie(leaf, lerp(kLyingSecondsMin, kLyingSecondsMax, landed.next()));
}

// A character that walks past pushes a leaf up, forward and aside.
bool lifted_by_feet(inout Leaf leaf, LeafParams params, uint slot) {
    const float speed = length(params.feet_velocity);
    const float2 apart = leaf.position.xz - params.feet.xz;
    Chance chance = chances(slot, leaf.lives ^ 0x7F4A7C15u);
    const float limit = lerp(kFeetSpeedMin, kFeetSpeedMax, chance.next());
    if (params.feet_radius <= 0.0 || speed <= limit ||
        length(apart) > params.feet_radius + kFeetReach ||
        abs(leaf.position.y - params.feet.y) > 0.4) {
        return false;
    }
    const float2 ahead = params.feet_velocity / speed;
    const float2 across = float2(-ahead.y, ahead.x);
    const float2 aside = dot(apart, across) < 0.0 ? -across : across;
    const float push = min(speed, kFeetPushMax) * lerp(0.6, 1.2, chance.next());
    const float2 along = push * (0.4 * aside + 0.25 * ahead);
    ++leaf.lives;
    take_off(leaf, lerp(0.3, 0.7, chance.next()));
    leaf.velocity = float3(along.x, 0.6 + 0.3 * push, along.y);
    return true;
}

void rest(inout Leaf leaf, LeafParams params, uint slot) {
    leaf.age += params.time_step;
    leaf.left -= params.time_step;
    leaf.lift = max(leaf.lift - params.time_step / kArriveSeconds, 0.0);
    if (leaf.left <= 0.0) {
        ++leaf.lives;
        wait(leaf, kWaitingSeconds * first_chance(slot, leaf.lives));
        return;
    }
    const bool whole = leaf.left > kFadeSeconds && leaf.lift == 0.0; // it neither shrinks nor grows
    if (whole && lifted_by_feet(leaf, params, slot)) {
        return;
    }
    const Ground ground = ground_at(leaf.position.xz);
    const float over = leaf.position.y - kRestLift - ground.height;
    if (over > 0.05) {
        take_off(leaf, 0.0); // what it lay on is gone
        return;
    }
    if (over < -0.3) {
        return; // something stands on it
    }
    leaf.position.y = ground.height + kRestLift;
    const float4 settled = turn_between(turned(leaf.rotation, float3(0.0, 0.0, 1.0)), ground.normal,
                                        turned(leaf.rotation, float3(1.0, 0.0, 0.0)));
    leaf.rotation = normalize(after(normalize(lerp(float4(0.0, 0.0, 0.0, 1.0), settled,
                                                   1.0 - exp(-12.0 * params.time_step))),
                                    leaf.rotation));

    Chance chance = chances(slot, leaf.lives ^ 0x9E3779B9u);
    const float eager = chance.next();
    const float limit = lerp(kRiseWindMin, kRiseWindMax, eager * eager);
    if (whole && leaf.age > 0.5 + 2.5 * chance.next() &&
        length(ground_wind(params, leaf.position)) > limit) {
        ++leaf.lives;
        take_off(leaf, lerp(0.6, 1.0, chance.next()));
        leaf.velocity = float3(0.0, 0.8, 0.0);
    }
}

[shader("compute")][numthreads(kLeafGroupSize, 1, 1)]
void main(uint3 id : SV_DispatchThreadID) {
    const LeafParams params = pass.params[0];
    const uint slot = id.x;
    Leaf leaf = pass.leaves[slot];
    if (float(slot) >= params.in_use) {
        leaf.state = kLeafNew;
        leaf.size = 0.0;
        pass.leaves[slot] = leaf;
        return;
    }
    if ((params.flags & kLeavesSpread) != 0u) {
        leaf.lives = 0;
        leaf.lift = 0.0;
        if (slot < params.births) {
            lie_near_crown(leaf, params, slot, 0.0);
        } else {
            wait(leaf, 0.0);
        }
        Chance chance = chances(slot, leaf.lives ^ 0x2545F491u);
        if (leaf.state == kLeafLying && chance.next() < 0.1) {
            // Some are on their way down.
            leaf.position.y += 0.2 + 3.0 * chance.next();
            take_off(leaf, 0.0);
            leaf.age = 10.0 * chance.next();
        }
    } else if (leaf.state == kLeafNew) {
        wait(leaf, 4.0 * kWaitingSeconds * first_chance(slot, leaf.lives));
    } else if (leaf.state == kLeafWaiting) {
        leaf.left -= params.time_step;
        if (leaf.left <= 0.0 && !hang_in_crown(leaf, params, slot)) {
            leaf.left = 0.5;
        }
    } else if (leaf.state == kLeafHanging) {
        leaf.left -= params.time_step;
        if (leaf.left <= 0.0) {
            take_off(leaf, 0.0);
        }
    } else if (leaf.state == kLeafFlying) {
        fly(leaf, params, slot);
    } else {
        rest(leaf, params, slot);
    }
    if (leaf.state != kLeafWaiting && is_lost(params, leaf.position)) {
        lie_near_crown(leaf, params, slot, lerp(kRimStart, kRange, 0.5));
        leaf.lift = leaf.state == kLeafLying ? 1.0 : 0.0;
    }

    leaf.size = 0.0;
    if (leaf.state != kLeafWaiting) {
        Chance chance = chances(slot, 0x68E31DA4u);
        const float shown = leaf.state == kLeafHanging ? 1.0 - leaf.left
                            : leaf.state == kLeafLying
                                ? saturate(leaf.left / kFadeSeconds) * (1.0 - leaf.lift)
                            : leaf.left > 0.0 ? leaf.left / kUnderSeconds
                                              : 1.0;
        leaf.size = kLeafLength * lerp(0.7, 1.3, chance.next()) * saturate(shown) *
                    (1.0 - smoothstep(kRimStart, kRange, away(params, leaf.position))) *
                    saturate(params.in_use - float(slot));
        const float hue = chance.next();
        leaf.color = lerp(params.color_first, params.color_second, hue) *
                     lerp(0.75, 1.25, chance.next());
        leaf.seed = chance.hash;
    }
    pass.leaves[slot] = leaf;
}
