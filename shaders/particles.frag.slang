// particles.frag.slang - a soft speck (ADR-0056 Decision 4) into the particles' own image, which
// starts empty: blended with straight alpha it ends up with the light times the coverage (rgb) and
// the coverage (a). The scene's depth hides what lies behind a surface and softens what touches one.
#include "particles.slang"

// Over this distance in front of a surface a particle fades (m).
static const float kSoftDistance = 0.15;

[shader("fragment")] float4 main(ParticleVertex input) : SV_Target {
    const float edge = saturate(1.0 - dot(input.corner, input.corner));
    float coverage = input.color.a * edge * edge;
    // Reverse-Z: 0 is no surface.
    const float depth = pass.scene_depth.Load(int3(int2(input.position.xy), 0));
    if (depth > 0.0) {
        const ParticleParams params = pass.params[0];
        const float surface = params.depth_scale / (depth + params.depth_offset);
        coverage *= saturate((surface - input.view_depth) / kSoftDistance);
    }
    return float4(input.color.rgb, coverage);
}
