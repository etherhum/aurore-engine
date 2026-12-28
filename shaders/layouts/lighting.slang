// layouts/lighting.slang - the light records and the clustered-forward grid (spec 0008).
//
// The modules of shaders/layouts/ are the only definition of every record and constant shared by
// the CPU and the GPU (ADR-0043 Decision 3). Shaders `import` them; the build generates
// <aurore/gpu_layouts/<module>.hpp> from their reflection (engine/gpu_layouts), with the offsets,
// sizes and strides slangc gives them. They hold only imports, structs and `static const uint`
// constants. A float3 is 16-byte aligned: follow it with the scalar that shares its row.
import attributes;

static const uint kMaxLights = 64;

// The cluster grid: 2D screen tiles (a 16:9 aspect) by logarithmic depth slices, and the most point
// lights and spots one cluster references.
static const uint kClusterGridX = 16;
static const uint kClusterGridY = 9;
static const uint kClusterGridZ = 24;
static const uint kMaxLightsPerCluster = 32;

// LightData::type.
static const uint kLightTypeDirectional = 0;
static const uint kLightTypePoint = 1;
static const uint kLightTypeSpot = 2;

// LightData::shadow_index of a light without a shadow map.
static const uint kNoLightShadow = 0xFFFFFFFFu;

// One light (an array of kMaxLights), 64 bytes for every type (ADR-0058 Decision 2).
struct LightData {
    // World-space position (point, spot) or direction (directional).
    [CppDefault("0.0F, -1.0F, 0.0F")] float3 position_or_direction;
    float range; // m, points and spots
    [CppDefault("1.0F, 1.0F, 1.0F")] float3 color;
    [CppDefault("1.0F")] float intensity;
    [CppDefault("0.0F, -1.0F, 0.0F")] float3 direction; // where a spot shines, a unit vector
    uint type;                                          // kLightType*
    // A spot's falloff by angle is saturate(cosine * cone_scale + cone_offset) squared
    // (punctual_light.slang); lighting::spot_cone makes both terms from the angles.
    float cone_scale;
    [CppDefault("1.0F")] float cone_offset;
    [CppDefault("1.0F")] float fog_strength; // the light's share in the fog, points and spots
    [CppDefault("kNoLightShadow")] uint shadow_index;
};

// One cluster's slice of the light index list, written by light_culling.comp.slang.
struct ClusterLightRange {
    uint offset;
    uint count;
};

// light_culling.comp.slang: the camera that rebuilds each cluster's view-space bounds and moves the
// lights into view space.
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
