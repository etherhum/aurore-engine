// environment_background.frag.slang - ADR-0023 section 7 (0024:T005): the optional visible
// environment of the lit Renderer view. Each pixel looks up level 0 of the device-global
// prefiltered cube along the camera ray (rotated by the authored yaw), scales it by the authored
// intensity and applies the same ACES tone map as the lit shader, so the background and the
// lighting share one colour path. Level 0 is a 256 px face, so it is soft at high zoom (a
// sharper background is a later option).
//
// ENTITY_ID_OUTPUT = 1 adds the R32G32_UINT id target of the editor's lit pipelines and writes the
// null entity (ecs::kNullEntity = {0xFFFFFFFF, 0}, the same as the id target's clear value) there,
// so a click on the background deselects exactly like a click on nothing. Other words would read
// back as an unknown entity and the pick would be refused.
#include "environment_params.slang"
#include "tone_mapping.slang"

// Matches aurore::scene_renderer::BackgroundPushConstants (48 B): the camera ray basis. A pixel at
// NDC (x, y) looks along forward + x * right_scaled - y * up_scaled (NDC y is down; the scaled axes
// carry tan(fov / 2) and the aspect ratio).
struct PushConstants {
    float3 forward;
    float _pad0;
    float3 right_scaled;
    float _pad1;
    float3 up_scaled;
    float _pad2;
};

[[vk::push_constant]]
PushConstants pc;

[[vk::binding(7, 0)]]
SamplerCube<float4> environmentSpecular;

[[vk::binding(9, 0)]]
StructuredBuffer<EnvironmentParams> environmentParams;

struct FragmentInput {
    float4 position : SV_Position;
    float2 ndc : TEXCOORD0;
};

float4 background_color(FragmentInput input) {
    const EnvironmentParams environment = environmentParams[0];
    const float3 ray = normalize(pc.forward + input.ndc.x * pc.right_scaled - input.ndc.y * pc.up_scaled);
    const float3 radiance =
        environmentSpecular.SampleLevel(environment_direction(environment, ray), 0.0).rgb *
        environment.intensity;
    return float4(aces_approx(radiance), 1.0);
}

#if ENTITY_ID_OUTPUT
struct FragmentOutput {
    float4 color : SV_Target0;
    uint2 entity : SV_Target1;
};

[shader("fragment")] FragmentOutput main(FragmentInput input) {
    FragmentOutput output;
    output.color = background_color(input);
    output.entity = uint2(0xFFFFFFFFu, 0u); // ecs::kNullEntity, the id target's clear value
    return output;
}
#else
[shader("fragment")] float4 main(FragmentInput input) : SV_Target {
    return background_color(input);
}
#endif
