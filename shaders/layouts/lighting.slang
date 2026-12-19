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
// lights one cluster references.
static const uint kClusterGridX = 16;
static const uint kClusterGridY = 9;
static const uint kClusterGridZ = 24;
static const uint kMaxLightsPerCluster = 32;

// LightData::type.
static const uint kLightTypeDirectional = 0;
static const uint kLightTypePoint = 1;

// One light (an array of kMaxLights). The pads are three scalars, not a float3, which would move to
// offset 48 and make the array stride 64 (the defect of 0021:T004).
struct LightData {
    // World-space position (point) or direction (directional).
    [CppDefault("0.0F, -1.0F, 0.0F")] float3 position_or_direction;
    float range; // m, point lights only
    [CppDefault("1.0F, 1.0F, 1.0F")] float3 color;
    [CppDefault("1.0F")] float intensity;
    uint type; // kLightType*
    float _pad0;
    float _pad1;
    float _pad2;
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
