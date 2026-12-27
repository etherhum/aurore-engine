// layouts/particles.slang - the particles around the camera (ADR-0056): one slot of a kind's buffer,
// the frame's record and the push constants of the passes. Lengths in metres, +y up.

static const uint kParticleDust = 0;
static const uint kParticlePollen = 1;
static const uint kParticleRain = 2;
static const uint kParticleSnow = 3;
static const uint kParticleKindCount = 4;
static const uint kParticleGroupSize = 64; // threads of the simulation

// One slot. The simulation moves `position` and the splash from frame to frame and writes the rest
// anew. A slot shows its splash while it has one, and its particle otherwise.
struct Particle {
    float3 position;
    float radius; // as drawn, at least a pixel; 0 is not drawn
    float4 color; // pre-exposed light behind the air in front of it (rgb), the centre's coverage (a)
    float3 landing; // where the drop landed last
    float splash;   // what is left of the splash there, from 1 to 0
};

// How the particles of one kind move and scatter light.
struct ParticleKind {
    float3 albedo;
    float anisotropy; // Henyey-Greenstein g
    float box_size;   // the box around the camera that they fill
    float radius;     // of a particle of mean size
    float fall_speed; // m/s
    float turbulence; // m/s
    float3 streak;    // m, its way while the shutter is open; 0 draws a speck
    float in_use;     // slots, the last one in part
    float drift_share;   // of ParticleParams::drift
    float opacity;       // of a particle as wide as it is drawn
    float splash_radius; // m; 0 for what lands without one
    uint falls;          // 1 for what falls from the sky, which the map from above stops
};

struct ParticleParams {
    float4x4 view_projection; // reverse-Z
    float3 camera_position;
    float time; // s, the wind's clock (scene_renderer::wind_time_seconds)
    float3 camera_forward;
    float time_step; // s
    float3 camera_right;
    float pixel_size; // of one pixel at a view depth of 1 m
    float3 camera_up;
    float near_plane;
    float3 drift; // m/s: the wind with its gust
    float cluster_range;
    float2 screen_size; // pixels
    float depth_scale;  // view depth = depth_scale / (the depth buffer's value + depth_offset)
    float depth_offset;
    ParticleKind kinds[kParticleKindCount];
};

// ParticlePushConstants::flags.
static const uint kParticleShadows = 1;     // the frame's cascades are valid
static const uint kParticlePointLights = 2; // the frame's light clusters are valid

// particles.vert.slang.
struct ParticleDrawPushConstants {
    uint kind;
    uint _pad0;
    uint _pad1;
    uint _pad2;
};

struct ParticlePushConstants {
    uint kind;
    uint flags;
    uint air_flags; // kPost* (layouts/frame.slang)
    uint _pad0;
};
