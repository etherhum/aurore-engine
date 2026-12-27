// particles.vert.slang - one small square that faces the camera for each particle (ADR-0056
// Decision 4). No vertex stream but the slots, one per instance (Particle of
// layouts/particles.slang); the corner comes from the vertex index.
#include "particles.slang"

[shader("vertex")] ParticleVertex main(uint vertex_id : SV_VulkanVertexID,
                                       [[vk::location(0)]] float4 place : INSTANCE0,
                                       [[vk::location(1)]] float4 color : INSTANCE1) {
    const ParticleParams params = pass.params[0];
    const float2 corner = float2(float(vertex_id & 1u), float(vertex_id >> 1u)) * 2.0 - 1.0;
    const float3 position =
        place.xyz + (params.camera_right * corner.x + params.camera_up * corner.y) * place.w;
    ParticleVertex output;
    output.position = mul(float4(position, 1.0), params.view_projection);
    output.corner = corner;
    output.color = color;
    output.view_depth = output.position.w;
    return output;
}
