// atmosphere_transmittance.comp.slang - ADR-0033 section 1 (0035:T001a): the transmittance lookup.
// Texel (x, y) holds the transmittance from the point and direction of Bruneton's mapping (x: view
// zenith, y: altitude; texel centres at unit i / (size - 1)) to the top of the atmosphere, by a
// midpoint march. Recorded in-frame by the scene renderer when the atmosphere settings change; the
// frame's AtmosphereParams record and the output are in the pass block.
import layouts.atmosphere;
#include "atmosphere_common.slang"

struct PassResources {
    StructuredBuffer<AtmosphereParams> atmosphere;
    [format("rgba16f")]
    RWTexture2DArray<float4> destination;
};

ParameterBlock<PassResources> pass;

[[vk::push_constant]]
TransmittancePushConstants pc;

[shader("compute")][numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= pc.width || id.y >= pc.height) {
        return;
    }
    const AtmosphereParams params = pass.atmosphere[0];
    const float2 unit = float2(id.xy) / float2(pc.width - 1, pc.height - 1);
    const float2 r_mu = transmittance_r_mu_from_unit(params, unit);
    const float r = r_mu.x;
    const float mu = r_mu.y;

    const float dt = atmosphere_distance_to_top(params, r, mu) / float(pc.steps);
    float3 depth = float3(0.0, 0.0, 0.0);
    for (uint i = 0; i < pc.steps; ++i) {
        const float t = (float(i) + 0.5) * dt;
        const float ri = sqrt(r * r + t * t + 2.0 * r * mu * t);
        depth += sample_atmosphere_medium(params, ri - params.bottom_radius).extinction * dt;
    }
    pass.destination[uint3(id.xy, 0)] = float4(exp(-depth), 1.0);
}
