// light_culling.comp.slang — spec 0008 T008: clustered forward-shading
// light culling compute pass. Runs once per frame, before the main
// color pass (see samples/lighting_demo/main.cpp, T009), building a
// per-cluster list of the point lights and spots that can affect each
// cluster cell. Its C++ twin is lighting/light_culling.hpp.
//
// One thread per cluster cell (numthreads(1,1,1), dispatched
// kClusterGridX x kClusterGridY x kClusterGridZ groups) - correctness-
// first, not yet optimized for GPU occupancy (this project measures
// before optimizing, per the constitution's priority order; revisit
// only if profiling shows this pass is a real bottleneck).
//
// The grid constants and the records are layouts/lighting.slang.
//
// Directional lights are NOT tested/culled here (research.md Question
// 3) - a directional light affects every cluster and is instead added
// unconditionally by the fragment shader (T010), not stored in any
// cluster's index list; this pass only processes points and spots.

import layouts.lighting;

[[vk::push_constant]]
CullingPushConstants pc;

// The buffers the frame block (frame_block.slang) hands to the passes that shade.
struct PassResources {
    StructuredBuffer<LightData> lights;
    RWStructuredBuffer<ClusterLightRange> cluster_ranges;
    RWStructuredBuffer<uint> light_indices;
};

ParameterBlock<PassResources> pass;

// Logarithmic depth-slice boundary (Doom 2016's published clustered-
// forward formula, cited in research.md): slice 0 starts at near_plane,
// slice kClusterGridZ ends at far_plane, slices grow geometrically.
float slice_to_z(uint slice) {
    return pc.near_plane * pow(pc.far_plane / pc.near_plane, float(slice) / float(kClusterGridZ));
}

// How much wider the cone test is, per metre of distance: the rounding of a narrow cone's sine.
static const float kConeCullingSlack = 1e-4;

// Whether a spot's cone reaches a sphere, all in view space (Wronski, "Cull that cone!"). It may say
// yes for a sphere just outside, never no for one that the cone touches (ADR-0058 Decision 4).
bool cone_reaches_sphere(float3 apex, float3 axis, float cone_scale, float cone_offset,
                         float3 centre, float radius) {
    // The falloff is zero from this cosine on.
    const float cos_outer = clamp(-cone_offset / cone_scale, 0.0, 1.0);
    const float sin_outer = sqrt(1.0 - cos_outer * cos_outer);
    const float3 offset = centre - apex;
    const float along = dot(offset, axis);
    // Not the root of a difference of squares, which is centimetres off at 300 m.
    const float across = length(offset - axis * along);
    const float reach = radius + length(offset) * kConeCullingSlack;
    return cos_outer * across - sin_outer * along <= reach && along >= -reach;
}

[shader("compute")][numthreads(1, 1, 1)] void main(uint3 dispatchThreadID : SV_DispatchThreadID) {
    const uint tile_x = dispatchThreadID.x;
    const uint tile_y = dispatchThreadID.y;
    const uint slice = dispatchThreadID.z;
    if (tile_x >= kClusterGridX || tile_y >= kClusterGridY || slice >= kClusterGridZ) {
        return;
    }

    const uint cluster_index =
        tile_x + tile_y * kClusterGridX + slice * kClusterGridX * kClusterGridY;

    const float z_near = slice_to_z(slice);
    const float z_far = slice_to_z(slice + 1);

    const float tan_y = pc.tan_half_fov_y;
    const float tan_x = tan_y * pc.aspect;

    // Tile bounds in [-1, 1] NDC-like X/Y range. Y is inverted below
    // (Vulkan/screen convention: +Y = down, tile_y = 0 is the TOP row)
    // relative to view-space Y (+Y = up, this engine's existing
    // convention, matching camera.hpp's perspective() Y-flip on the
    // projection matrix) - discovered as a real bug (T014, spec
    // 0009-shadows manual verification): without the flip, each
    // cluster's view-space AABB was constructed with Y inverted
    // relative to the fragment shader's screen-space tile_y lookup
    // (textured_mesh.frag.slang), so a fragment could read a
    // DIFFERENT cluster's light list than the one actually
    // geometrically overlapping it - producing a hard-edged
    // "light cut off by a square" artifact (only visible/noticed once
    // spec 0009 T011 added the ground plane, a large continuous
    // surface where the mismatch became visually obvious - previously
    // masked by the sphere grid's small individual objects).
    const float u0 = (float(tile_x) / float(kClusterGridX)) * 2.0 - 1.0;
    const float u1 = (float(tile_x + 1) / float(kClusterGridX)) * 2.0 - 1.0;
    const float v0 = (float(tile_y) / float(kClusterGridY)) * 2.0 - 1.0;
    const float v1 = (float(tile_y + 1) / float(kClusterGridY)) * 2.0 - 1.0;

    // View-space AABB spanning this cluster's 8 frustum corners
    // (view space looks down -Z, per this engine's existing convention).
    float3 min_corner = float3(1e30, 1e30, 1e30);
    float3 max_corner = float3(-1e30, -1e30, -1e30);
    const float us[2] = {u0, u1};
    const float vs[2] = {v0, v1};
    const float zs[2] = {z_near, z_far};
    for (int zi = 0; zi < 2; ++zi) {
        const float z = zs[zi];
        for (int ui = 0; ui < 2; ++ui) {
            for (int vi = 0; vi < 2; ++vi) {
                // -vs[vi]: see the Y-flip comment above.
                const float3 p = float3(us[ui] * tan_x * z, -vs[vi] * tan_y * z, -z);
                min_corner = min(min_corner, p);
                max_corner = max(max_corner, p);
            }
        }
    }

    uint count = 0;
    const uint base_offset = cluster_index * kMaxLightsPerCluster;
    for (uint i = 0; i < pc.light_count && count < kMaxLightsPerCluster; ++i) {
        const LightData light = pass.lights[i];
        if (light.type == kLightTypeDirectional) {
            continue;
        }
        // mul(vector, matrix) compiles to matrix * vector in Slang
        // (verified empirically, M5 T012) - matches this codebase's
        // established convention for view/projection transforms.
        const float3 view_pos = mul(float4(light.position_or_direction, 1.0), pc.view).xyz;
        const float3 closest = clamp(view_pos, min_corner, max_corner);
        const float3 d = view_pos - closest;
        const float dist_sq = dot(d, d);
        bool reaches = dist_sq <= light.range * light.range;
        if (reaches && light.type == kLightTypeSpot) {
            reaches = cone_reaches_sphere(
                view_pos, mul(float4(light.direction, 0.0), pc.view).xyz, light.cone_scale,
                light.cone_offset, (min_corner + max_corner) * 0.5,
                length(max_corner - min_corner) * 0.5);
        }
        if (reaches) {
            pass.light_indices[base_offset + count] = i;
            count++;
        }
    }

    pass.cluster_ranges[cluster_index].offset = base_offset;
    pass.cluster_ranges[cluster_index].count = count;
}
