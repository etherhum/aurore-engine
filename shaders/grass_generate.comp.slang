// grass_generate.comp.slang - ADR-0037 section 1 (0038:T003b): the procedural ground grass's
// generation and culling. The grass buffer (set 1 binding 5, one storage range) holds the one
// indirect draw's arguments, the terrain's heights and layer weights and the generated blades, at
// the byte offsets of the VegetationParams record's grass block (set 0 binding 18); its C++ twin
// is scene_renderer/grass_logic.{hpp,cpp} (grass_blade), whose maths this shader mirrors.
//
// Mode 0 (one thread): resets the arguments (the blade strip's index count, no instance).
// Mode 1 (one thread per cell of the record's grid, 8 x 8 groups): places the cell's blade (a
// hashed jitter in the cell, kept by the terrain's layer weights times the densities over the
// largest density and by the distance thinning, shrunk as it thins), culls it against the main
// view and appends it: the slot comes from an atomic add on the instance count; a slot past the
// capacity is not written.
// Mode 2 (one thread): clamps the instance count to the capacity.

#include "vegetation_params.slang"
#include "grass.slang"

[[vk::binding(18, 0)]]
StructuredBuffer<VegetationParams> vegetation_params;

[[vk::binding(5, 1)]]
RWByteAddressBuffer grass;

// Matches aurore::scene_renderer's GrassPushConstants (16 B).
struct PushConstants {
    uint mode; // 0: reset, 1: generate, 2: clamp
    uint _pad0;
    uint _pad1;
    uint _pad2;
};

[[vk::push_constant]]
PushConstants pc;

float sample_height(VegetationParams params, uint x, uint z) {
    const uint index = z * params.grass_sample_count + x;
    const uint word = grass.Load(params.grass_heights_offset + (index >> 1u) * 4u);
    return float((index & 1u) != 0u ? word >> 16u : word & 0xFFFFu);
}

float4 sample_weights(VegetationParams params, uint x, uint z) {
    const uint word = grass.Load(params.grass_weights_offset + (z * params.grass_sample_count + x) * 4u);
    return float4(float(word & 0xFFu), float((word >> 8u) & 0xFFu), float((word >> 16u) & 0xFFu),
                  float(word >> 24u));
}

// scene_renderer::grass_ground: the triangle-split height and plane normal, the bilinear weights.
bool ground_at(VegetationParams params, float x, float z, out float height, out float3 normal,
               out float4 weights) {
    height = 0.0;
    normal = float3(0.0, 1.0, 0.0);
    weights = float4(0.0, 0.0, 0.0, 0.0);
    const uint n = params.grass_sample_count;
    const float spacing = params.grass_terrain.w;
    const float half_extent = float(n - 1) * spacing * 0.5;
    const float last = float(n - 1);
    const float sx = (x - params.grass_terrain.x + half_extent) / spacing;
    const float sz = (z - params.grass_terrain.z + half_extent) / spacing;
    if (sx < 0.0 || sz < 0.0 || sx > last || sz > last) {
        return false;
    }
    const uint i = min(uint(sx), n - 2);
    const uint j = min(uint(sz), n - 2);
    const float fx = sx - float(i);
    const float fz = sz - float(j);
    const float h00 = sample_height(params, i, j);
    const float h10 = sample_height(params, i + 1, j);
    const float h01 = sample_height(params, i, j + 1);
    const float h11 = sample_height(params, i + 1, j + 1);
    const bool lower = fx >= fz;
    const float h = lower ? h00 + fx * (h10 - h00) + fz * (h11 - h10)
                          : h00 + fz * (h01 - h00) + fx * (h11 - h01);
    const float to_meters = params.grass_view.w / 65535.0;
    const float dx = (lower ? h10 - h00 : h11 - h01) * to_meters / spacing;
    const float dz = (lower ? h11 - h10 : h01 - h00) * to_meters / spacing;
    height = params.grass_terrain.y + h * to_meters;
    normal = normalize(float3(-dx, 1.0, -dz));
    const float4 bottom = lerp(sample_weights(params, i, j), sample_weights(params, i + 1, j), fx);
    const float4 top = lerp(sample_weights(params, i, j + 1), sample_weights(params, i + 1, j + 1), fx);
    weights = lerp(bottom, top, fz) / 255.0;
    return true;
}

[shader("compute")]
[numthreads(8, 8, 1)]
void main(uint3 id: SV_DispatchThreadID) {
    const VegetationParams params = vegetation_params[0];
    if ((params.flags & kVegetationFlagGrass) == 0u) {
        return;
    }
    const uint args = params.grass_args_offset;
    if (pc.mode == 0u) {
        if (id.x == 0u && id.y == 0u) {
            grass.Store(args + 0u, kGrassBladeIndexCount);
            grass.Store(args + 4u, 0u);
            grass.Store(args + 8u, 0u);
            grass.Store(args + 12u, 0u);
            grass.Store(args + 16u, 0u);
        }
        return;
    }
    if (pc.mode == 2u) {
        if (id.x == 0u && id.y == 0u) {
            grass.Store(args + 4u, min(grass.Load(args + 4u), params.grass_capacity));
        }
        return;
    }
    if (id.x >= uint(params.grass_grid.z) || id.y >= uint(params.grass_grid.w)) {
        return;
    }
    const int cell_x = params.grass_grid.x + int(id.x);
    const int cell_z = params.grass_grid.y + int(id.y);
    const float cell = params.grass_view.y;
    if (!(cell > 0.0) || !(params.grass_max_density > 0.0)) {
        return;
    }
    // The cell's hash chain: jitter x, jitter z, keep, thin, height, width, yaw, lean, colour.
    uint hash = grass_hash((uint(cell_x) * 0x8DA6B343u) ^ (uint(cell_z) * 0xD8163841u) ^ 0x2545F491u);
    float random[9];
    for (uint r = 0; r < 9; ++r) {
        random[r] = grass_unit(hash);
        hash = grass_hash(hash);
    }
    const float x = (float(cell_x) + random[0]) * cell;
    const float z = (float(cell_z) + random[1]) * cell;
    float ground_height;
    float3 ground_normal;
    float4 weights;
    if (!ground_at(params, x, z, ground_height, ground_normal, weights)) {
        return;
    }
    const float density = dot(weights, params.grass_density);
    if (!(random[2] < density / params.grass_max_density)) {
        return;
    }
    const float distance = length(float2(x, z) - params.camera_position.xz);
    const float thinning = grass_thinning(distance, params.grass_view.x);
    if (!(random[3] < thinning)) {
        return;
    }
    const float shrink =
        saturate((thinning - random[3]) / max(1.0 - random[3], 1.0e-4) * kGrassShrinkSharpness);
    const float height = lerp(params.grass_blade.x, params.grass_blade.y, random[4]) * shrink;
    const float width = lerp(params.grass_blade.z, params.grass_blade.w, random[5]);
    const float3 center = float3(x, ground_height + height * 0.5, z);
    if (grass_sphere_outside(params.view_projection[0], center,
                             height + width + params.grass_shadow_margin)) {
        return;
    }
    uint slot;
    grass.InterlockedAdd(args + 4u, 1u, slot);
    if (slot >= params.grass_capacity) {
        return;
    }
    const uint variation = uint(round(saturate(random[7]) * 255.0)) |
                           (uint(round(saturate(random[8]) * 255.0)) << 8u);
    const uint address = params.grass_output_offset + slot * kGrassBladeSize;
    grass.Store4(address, uint4(asuint(x), asuint(ground_height), asuint(z), asuint(height)));
    grass.Store4(address + 16u, uint4(asuint(width), asuint(random[6] * kGrassTwoPi),
                                      grass_pack_normal(ground_normal), variation));
}
