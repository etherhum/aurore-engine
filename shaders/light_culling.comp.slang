// light_culling.comp.slang — spec 0008 T008: clustered forward-shading
// light culling compute pass. Runs once per frame, before the main
// color pass (see samples/lighting_demo/main.cpp, T009), building a
// per-cluster list of point lights that can affect each cluster cell.
//
// One thread per cluster cell (numthreads(1,1,1), dispatched
// kClusterGridX x kClusterGridY x kClusterGridZ groups) - correctness-
// first, not yet optimized for GPU occupancy (this project measures
// before optimizing, per the constitution's priority order; revisit
// only if profiling shows this pass is a real bottleneck).
//
// Cluster grid/light constants mirror
// engine/lighting/include/aurore/lighting/cluster_config.hpp exactly
// (kClusterGridX/Y/Z, kMaxLights, kMaxLightsPerCluster) - duplicated
// here rather than shared via a common include, matching this
// codebase's existing pattern of cross-checked-but-duplicated GPU
// struct/constant declarations between C++ and each Slang shader file
// (see MaterialParams/LightData's precedent).
//
// LightData/ClusterLightRange struct layouts must match
// engine/lighting/include/aurore/lighting/light_data.hpp byte-for-byte
// - verified via `slangc -target glsl`, not assumed (mirrors M5 T012/
// M6 T007/M7's technique).
//
// Directional lights are NOT tested/culled here (research.md Question
// 3) - a directional light affects every cluster and is instead added
// unconditionally by the fragment shader (T010), not stored in any
// cluster's index list; this pass only processes Point-type lights.

static const uint kClusterGridX = 16;
static const uint kClusterGridY = 9;
static const uint kClusterGridZ = 24;
static const uint kMaxLightsPerCluster = 32;

static const uint kLightTypePoint = 1;

// Three scalar pads, not a float3 (16-byte aligned in std430, which made the stride 64): the
// 48-byte layout must match aurore::lighting::LightData (tests/test_shader_ports.cpp).
struct LightData {
    float3 position_or_direction;
    float range;
    float3 color;
    float intensity;
    uint type;
    float _pad0;
    float _pad1;
    float _pad2;
};

struct ClusterLightRange {
    uint offset;
    uint count;
};

// Per-frame camera data needed to reconstruct each cluster's view-space
// AABB and to transform light positions into view space for the
// sphere-vs-AABB test - discovered necessary during implementation
// (T008), not anticipated when compute-pipeline push constants were
// first added (T005/T007 assumed none needed).
struct CullingPushConstants {
    float4x4 view;
    float near_plane;
    float far_plane;
    float tan_half_fov_y;
    float aspect;
    uint light_count;
    uint _pad0;
    uint _pad1;
    uint _pad2;
};

[[vk::push_constant]]
CullingPushConstants pc;

[[vk::binding(2, 0)]]
StructuredBuffer<LightData> lights;

[[vk::binding(3, 0)]]
RWStructuredBuffer<ClusterLightRange> clusterRanges;

[[vk::binding(4, 0)]]
RWStructuredBuffer<uint> lightIndexList;

// Logarithmic depth-slice boundary (Doom 2016's published clustered-
// forward formula, cited in research.md): slice 0 starts at near_plane,
// slice kClusterGridZ ends at far_plane, slices grow geometrically.
float slice_to_z(uint slice) {
    return pc.near_plane * pow(pc.far_plane / pc.near_plane, float(slice) / float(kClusterGridZ));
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
        const LightData light = lights[i];
        if (light.type != kLightTypePoint) {
            continue;
        }
        // mul(vector, matrix) compiles to matrix * vector in Slang
        // (verified empirically, M5 T012) - matches this codebase's
        // established convention for view/projection transforms.
        const float3 view_pos = mul(float4(light.position_or_direction, 1.0), pc.view).xyz;
        const float3 closest = clamp(view_pos, min_corner, max_corner);
        const float3 d = view_pos - closest;
        const float dist_sq = dot(d, d);
        if (dist_sq <= light.range * light.range) {
            lightIndexList[base_offset + count] = i;
            count++;
        }
    }

    clusterRanges[cluster_index].offset = base_offset;
    clusterRanges[cluster_index].count = count;
}
