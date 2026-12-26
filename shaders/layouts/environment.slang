// layouts/environment.slang - the image-based lighting record (ADR-0023 sections 3 and 4) and the
// push constants of the passes that build an environment.
import attributes;

static const uint kEnvironmentFlagHasEnvironment = 1; // EnvironmentParams::flags

struct EnvironmentParams {
    // The EnvironmentDiffuse of an image environment, zero for a sky's.
    float4 diffuse_sh[9];
    [CppDefault("1.0F")] float intensity;
    [CppDefault("1.0F")] float yaw_cos;
    float yaw_sin;
    float mip_count;
    uint flags;
    // EV100 minus the default 15 (ADR-0033 section 5, 0035:T001b), written whether or not the frame
    // has an environment: a zeroed record is the default exposure.
    float ev100_offset;
    uint _pad0;
    uint _pad1;
};

// Nine RGB coefficients of the cosine-convolved diffuse spherical harmonics, with the basis constants
// and the lobe weights folded in (evaluate_environment_diffuse_sh): the head of an EnvironmentParams
// record, or the buffer environment_diffuse_projection.comp.slang writes for a sky.
struct EnvironmentDiffuse {
    float4 coefficients[9];
};

// environment_equirect_to_cube and environment_cube_downsample.comp.slang.
struct FaceSizePushConstants {
    uint face_size; // the destination level's face size
    uint _pad0;
    uint _pad1;
    uint _pad2;
};

// environment_prefilter.comp.slang.
struct PrefilterPushConstants {
    uint face_size;   // the destination level's face size
    uint source_size; // the source cube's mip 0 face size
    uint source_mips; // the number of mips of the source chain
    uint sample_count;
    float roughness; // perceptual roughness of this level
    uint first_face; // the dispatch covers the cube faces from this one on
    float _pad0;
    float _pad1;
};

// environment_brdf_lookup.comp.slang.
struct BrdfPushConstants {
    uint size;
    uint sample_count;
    uint _pad0;
    uint _pad1;
};

// sky_light_fade.comp.slang.
struct SkyLightFadePushConstants {
    uint face_size; // the level's
    uint level;
    float amount; // of the way to the built environment
    uint _pad0;
};

// environment_diffuse_projection.comp.slang.
struct DiffuseProjectionPushConstants {
    uint face_size; // the face size of the projected level
    float lod;      // that level's mip index in the bound chain
    uint _pad0;
    uint _pad1;
};
