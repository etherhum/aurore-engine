// The scene renderer's frame block (ADR-0043 Decisions 2 and 5, 0044:T007): the lights and their
// clusters, the sun's cascades and shadow map, the spots' shadow maps, the exposure, the
// environment, the atmosphere, the fog, the clouds' shadows and the map from above of one frame, read
// by every pass that shades.
// SceneRenderer::frame_block gives it whole, with black images where a frame has no environment, sky,
// fog volume, clouds or map. A pass that writes one of these resources (the light culling, the
// atmosphere lookups, the fog integration, the clouds' shadows, the map from above) does not bind
// this block: it names what it reads in its own.
import layouts.atmosphere;
import layouts.clouds;
import layouts.cover;
import layouts.environment;
import layouts.fog;
import layouts.lighting;
import layouts.shadows;

struct FrameResources {
    StructuredBuffer<LightData> lights; // [0] is the sun, or the moon at night, whose intensity is 0 without one
    StructuredBuffer<ClusterLightRange> cluster_ranges;
    StructuredBuffer<uint> light_indices; // the slices cluster_ranges names

    StructuredBuffer<ShadowCascadeData> shadow_cascades;
    DepthTexture2DArray shadow_map; // one layer per cascade
    SamplerComparisonState shadow_sampler;
    // The maps of the spots, which spot_shadow.slang reads: only in a frame that draws them.
    StructuredBuffer<SpotShadowData> spot_shadows;
    DepthTexture2DArray spot_shadow_map; // one layer per record

    StructuredBuffer<ExposureState> exposure; // one record: of all the light this frame writes
    StructuredBuffer<EnvironmentParams> environment; // one record
    // The diffuse coefficients of an image environment or of the sky (ADR-0033 section 4). Read these,
    // never the record's own, which are zero for a sky.
    StructuredBuffer<EnvironmentDiffuse> environment_diffuse;
    // The same without the clouds, which are lit by it.
    StructuredBuffer<EnvironmentDiffuse> clear_sky_diffuse;
    TextureCube<float4> environment_specular; // the prefiltered chain
    Texture2D<float4> environment_brdf;       // the split-sum lookup

    StructuredBuffer<AtmosphereParams> atmosphere; // one record
    Texture2D<float4> atmosphere_transmittance;
    Texture2D<float4> atmosphere_multi_scattering;
    Texture2DArray<float4> atmosphere_sky_view; // one layer per source of the sky's light
    Texture3D<float4> atmosphere_aerial_perspective;

    StructuredBuffer<FogParams> fog; // one record
    Texture3D<float4> fog_volume;    // integrated: in-scattering rgb, transmittance a

    StructuredBuffer<CloudShadowParams> cloud_shadow; // one record
    Texture2D<float4> cloud_shadow_map;               // cloud_shadow.slang reads it

    StructuredBuffer<CoverParams> cover; // one record, with the wetness of the surfaces
    Texture2D<float> cover_map;          // wet_surface.slang reads it

    SamplerState linear_clamp;
};

ParameterBlock<FrameResources> frame;
