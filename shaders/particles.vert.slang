// particles.vert.slang - one small square for each particle (ADR-0056 Decision 4): a speck faces the
// camera, a drop is a streak along the way it goes while the shutter is open, and a splash stands on
// the surface. No vertex stream but the slots, one per instance (Particle of
// layouts/particles.slang); the corner comes from the vertex index.
#include "particles.slang"

[[vk::push_constant]]
ParticleDrawPushConstants pc;

[shader("vertex")] ParticleVertex main(uint vertex_id : SV_VulkanVertexID,
                                       [[vk::location(0)]] float4 place : INSTANCE0,
                                       [[vk::location(1)]] float4 color : INSTANCE1,
                                       [[vk::location(2)]] float4 landing : INSTANCE2) {
    const ParticleParams params = pass.params[0];
    const float3 streak = params.kinds[pc.kind].streak;
    const float2 corner = float2(float(vertex_id & 1u), float(vertex_id >> 1u)) * 2.0 - 1.0;
    const float radius = place.w;
    ParticleVertex output;
    output.shape = kShapeSpeck;
    float3 position = place.xyz;
    float3 across = params.camera_right * radius;
    float3 along = params.camera_up * radius;
    if (landing.w > 0.0) {
        output.shape = kShapeSplash;
        along = float3(0.0, radius, 0.0);
        position = landing.xyz + along;
    } else if (dot(streak, streak) > 0.0) {
        output.shape = kShapeStreak;
        position -= 0.5 * streak;
        along = 0.5 * streak + normalize(streak) * radius;
        // Seen from its end it is a speck.
        const float3 side = cross(streak, position - params.camera_position);
        const float width = length(side);
        across = width > 1e-5 ? side * (radius / width) : across;
    }
    position += across * corner.x + along * corner.y;
    output.position = mul(float4(position, 1.0), params.view_projection);
    output.corner = corner;
    output.color = color;
    output.view_depth = output.position.w;
    output.age = 1.0 - landing.w;
    output.seed = asuint(landing.x) ^ (asuint(landing.z) << 1u);
    return output;
}
