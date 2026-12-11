// grass.slang - the procedural ground grass's shared maths (ADR-0037 sections 1, 5 and 6,
// 0038:T003b). Included (never compiled alone) by grass_generate.comp.slang and grass.vert.slang,
// after vegetation_params.slang.
//
// The C++ mirror is aurore::scene_renderer's grass_logic.{hpp,cpp}, tested window-free; the
// constants below must match its own.

static const uint kGrassBladeIndexCount = 15;
static const uint kGrassBladeSize = 32; // scene_renderer::GrassBlade
static const float kGrassThinStart = 0.25;
static const float kGrassShrinkSharpness = 3.0;
static const float kGrassMaxLean = 0.35;
static const float kGrassFlexibility = 1.0;
static const float kGrassPushFalloff = 0.6;
static const float kGrassPushAmount = 0.9;
static const float kGrassTwoPi = 6.28318530718;

// One round of the PCG hash (Jarzynski and Olano 2020).
uint grass_hash(uint value) {
    const uint state = value * 747796405u + 2891336453u;
    const uint word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}

float grass_unit(uint hash) {
    return float(hash >> 8u) * (1.0 / 16777216.0);
}

// scene_renderer::grass_thinning.
float grass_thinning(float distance, float draw_distance) {
    if (!(draw_distance > 0.0)) {
        return 0.0;
    }
    const float start = draw_distance * kGrassThinStart;
    if (distance <= start) {
        return 1.0;
    }
    if (distance >= draw_distance) {
        return 0.0;
    }
    return (draw_distance - distance) / (draw_distance - start);
}

uint grass_snorm16(float value) {
    return uint(int(round(clamp(value, -1.0, 1.0) * 32767.0))) & 0xFFFFu;
}

float grass_from_snorm16(uint bits) {
    const int signed_bits = int(bits << 16) >> 16;
    return max(float(signed_bits) / 32767.0, -1.0);
}

// scene_renderer::pack_grass_normal / unpack_grass_normal.
uint grass_pack_normal(float3 normal) {
    return grass_snorm16(normal.x) | (grass_snorm16(normal.z) << 16u);
}

float3 grass_unpack_normal(uint word) {
    const float x = grass_from_snorm16(word & 0xFFFFu);
    const float z = grass_from_snorm16(word >> 16u);
    return float3(x, sqrt(max(1.0 - x * x - z * z, 0.0)), z);
}

// scene_renderer::sphere_outside_view with the depth planes (the main view, standard depth).
bool grass_sphere_outside(VegetationView view, float3 center, float radius) {
    const float4 x = float4(view.columns[0].x, view.columns[1].x, view.columns[2].x, view.columns[3].x);
    const float4 y = float4(view.columns[0].y, view.columns[1].y, view.columns[2].y, view.columns[3].y);
    const float4 z = float4(view.columns[0].z, view.columns[1].z, view.columns[2].z, view.columns[3].z);
    const float4 w = float4(view.columns[0].w, view.columns[1].w, view.columns[2].w, view.columns[3].w);
    float4 planes[6] = { w + x, w - x, w + y, w - y, z, w - z };
    for (uint p = 0; p < 6; ++p) {
        if (dot(planes[p].xyz, center) + planes[p].w < -radius * length(planes[p].xyz)) {
            return true;
        }
    }
    return false;
}

// scene_renderer::grass_blade_vertex: the unbent vertex at height fraction `t` and side `side`.
float3 grass_blade_vertex(float3 base, float height, float width, float yaw, uint variation,
                          float t, float side) {
    const float3 forward = float3(cos(yaw), 0.0, sin(yaw));
    const float3 across = float3(-sin(yaw), 0.0, cos(yaw));
    const float lean = (float(variation & 0xFFu) / 255.0) * kGrassMaxLean;
    return base + float3(0.0, height * t, 0.0) + forward * (lean * height * t * t) +
           across * (side * 0.5 * width * (1.0 - t));
}

// scene_renderer::grass_push: the vertex pushed away from the record's pushers, keeping its
// distance to the blade's base.
float3 grass_push(float3 position, float3 base, VegetationParams params) {
    const float3 relative = position - base;
    const float height = max(relative.y, 0.0);
    if (params.grass_pusher_count == 0 || !(height > 0.0)) {
        return position;
    }
    float2 push = float2(0.0, 0.0);
    for (uint i = 0; i < min(params.grass_pusher_count, 8u); ++i) {
        const float4 pusher = params.grass_pushers[i];
        const float strength = saturate(pusher.w);
        const float2 offset = base.xz - pusher.xy;
        const float distance = length(offset);
        const float radius = max(pusher.z, 0.0);
        if (!(strength > 0.0) || !(distance < radius + kGrassPushFalloff)) {
            continue;
        }
        const float weight =
            distance <= radius ? 1.0 : 1.0 - (distance - radius) / kGrassPushFalloff;
        const float2 direction = distance > 1.0e-4 ? offset / distance : float2(1.0, 0.0);
        push += direction * weight * strength;
    }
    const float push_length = length(push);
    if (!(push_length > 0.0)) {
        return position;
    }
    if (push_length > 1.0) {
        push /= push_length;
    }
    const float amount = kGrassPushAmount * height;
    const float3 moved = relative + float3(push.x * amount, 0.0, push.y * amount);
    return base + normalize(moved) * length(relative);
}
