// particles.frag.slang - a soft speck, streak or splash (ADR-0056 Decision 4) into the particles' own
// image, which starts empty: blended with straight alpha it ends up with the light times the
// coverage (rgb) and the coverage (a). The scene's depth hides what lies behind a surface and softens
// what touches one.
#include "particles.slang"
#include "wind.slang"

// Over this distance in front of a surface a particle fades (m), and a splash, which stands on one.
static const float kSoftDistance = 0.15;
static const float kSplashSoftDistance = 0.01;
static const uint kDroplets = 8;
static const float kDropletRadius = 0.11; // of the square's half side

// Droplets thrown up from the middle of the square's lower side, which fall back to it.
float splash_shape(float2 corner, float age, uint seed) {
    float shape = 0.0;
    uint hash = seed;
    for (uint i = 0; i < kDroplets; ++i) {
        hash = wind_pcg_hash(hash);
        // Spread evenly from side to side, so that they do not hide each other.
        const float side = (float(i) + float(hash >> 16u) * (1.0 / 65535.0)) *
                               (2.0 / float(kDroplets)) - 1.0;
        const float height = 0.3 + 1.2 * float(hash & 0xffffu) * (1.0 / 65535.0);
        // They leave from a small ring, not from one point.
        const float2 droplet = float2(side * (0.2 + 0.65 * age),
                                      4.0 * height * age * (1.0 - age) - 1.0 + kDropletRadius);
        const float2 offset = (corner - droplet) / kDropletRadius;
        shape = max(shape, saturate(1.0 - dot(offset, offset)));
    }
    return shape;
}

[shader("fragment")] float4 main(ParticleVertex input) : SV_Target {
    float coverage = input.color.a;
    float soft_distance = kSoftDistance;
    if (input.shape == kShapeSplash) {
        coverage *= splash_shape(input.corner, input.age, input.seed);
        soft_distance = kSplashSoftDistance;
    } else if (input.shape == kShapeStreak) {
        const float2 square = input.corner * input.corner;
        const float across = 1.0 - square.x;
        coverage *= saturate(across * across) * saturate(1.0 - square.y * square.y);
    } else {
        const float edge = saturate(1.0 - dot(input.corner, input.corner));
        coverage *= edge * edge;
    }
    // Reverse-Z: 0 is no surface.
    const float depth = pass.scene_depth.Load(int3(int2(input.position.xy), 0));
    if (depth > 0.0) {
        const ParticleParams params = pass.params[0];
        const float surface = params.depth_scale / (depth + params.depth_offset);
        coverage *= saturate((surface - input.view_depth) / soft_distance);
    }
    return float4(input.color.rgb, coverage);
}
