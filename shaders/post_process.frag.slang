// post_process.frag.slang - the scene renderer's post pass (ADR-0034 section 2, 0036:T001). A
// full-screen triangle (environment_background.vert.slang) over the caller's output that reads the
// renderer's HDR colour and depth targets from its pass block (they have the output's extent, so
// each pixel loads its own texel) and resolves them per pixel:
//
// - alpha 1 (scene radiance, pre-exposed by the lit and background shaders): the volumetric fog
//   (ADR-0034 sections 1 and 2, 0036:T002) from the integrated froxel volume up to the volumetric
//   distance and the analytic height fog beyond it, to the surface or, for the background, to the
//   camera's far plane; then the M32 aerial perspective where the depth holds a surface (the
//   background writes no depth), with its in-scattering multiplied by the frame's exposure
//   (compose.slang); then ACES;
// - alpha 0 (display-referred: unlit draws, the asset-preview rig, the debug heatmap and the clear
//   colour): passed through unchanged.
//
// The alpha written to the output is always 1. Exposure is linear, so pre-exposing the radiance
// and exposing the in-scattering here equals the former order (aerial perspective, exposure, ACES)
// of textured_mesh.frag.slang.
import layouts.frame;
import layouts.lighting;
#include "atmosphere_common.slang"
#include "cloud_rays.slang"
#include "cloud_shadow.slang"
#include "environment_params.slang"
#include "frame_block.slang"
#include "fog_common.slang"
#include "tone_mapping.slang"
#include "air.slang"

[[vk::push_constant]]
PostPushConstants pc;

struct PassResources {
    Texture2D<float4> scene_color;
    DepthTexture2D scene_depth;
    // Half the size, black in a frame without clouds: their light (rgb, pre-exposed) with their
    // transmittance (a), how far they are (r, kilometres times 1 - transmittance) and the surface
    // they were marched to (g, kilometres).
    Texture2D<float4> cloud_color;
    Texture2D<float4> cloud_distance;
    // What floats in front of all that (ADR-0056), black without particles: its pre-exposed light
    // (rgb), which has the air in front of it, and how much of the scene it hides (a).
    Texture2D<float4> particles;
    // The next frame's exposure, or this frame's own, whose change is 1, when it stays.
    StructuredBuffer<ExposureState> next_exposure;
};

ParameterBlock<PassResources> pass;

struct FragmentInput {
    float4 position : SV_Position;
    float2 ndc : TEXCOORD0;
};

#include "compose.slang"

[shader("fragment")] float4 main(FragmentInput input) : SV_Target {
    const int3 texel = int3(int2(input.position.xy), 0);
    const float4 scene = pass.scene_color.Load(texel);
    const float4 floating = floating_light(texel);
    // From the exposure the image was written in to the one that suits it.
    const float change = pass.next_exposure[0].change;
    if (scene.a < 0.5) {
        const float3 behind = scene.rgb * (1.0 - floating.a);
        return float4(floating.a > 0.0
                          ? behind + aces_approx(floating.rgb / floating.a * change) * floating.a
                          : scene.rgb,
                      1.0);
    }
    return float4(aces_approx(composed_light(input.position.xy, scene, floating) * change), 1.0);
}
