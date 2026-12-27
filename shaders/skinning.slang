// skinning.slang - moves a vertex with its four joints (ADR-0057): linear blending. The C++ twin is
// scene_renderer::move_vertex.
import layouts.skinning;

struct MovedVertex {
    float3 position;
    float3 normal;
    float3 tangent;
};

SkinningJoint blend_joints(StructuredBuffer<SkinningJoint> joints, uint first_joint,
                           SkinningWeights skin) {
    SkinningJoint blended;
    for (uint row = 0; row < 3; ++row) {
        blended.rows[row] = float4(0.0, 0.0, 0.0, 0.0);
        for (uint i = 0; i < 4; ++i) {
            const uint joint = first_joint + ((skin.joints >> (8 * i)) & 0xffu);
            blended.rows[row] += skin.weights[i] * joints[joint].rows[row];
        }
    }
    return blended;
}

// A joint that a clip shrinks to nothing leaves no direction: the stored one stays.
float3 unit_or(float3 direction, float3 fallback) {
    const float size = length(direction);
    return size > 1e-20 ? direction / size : fallback;
}

MovedVertex move_vertex(SkinningJoint joint, float3 position, float3 normal, float3 tangent) {
    const float3 x = joint.rows[0].xyz;
    const float3 y = joint.rows[1].xyz;
    const float3 z = joint.rows[2].xyz;
    MovedVertex moved;
    moved.position = float3(dot(x, position), dot(y, position), dot(z, position)) +
                     float3(joint.rows[0].w, joint.rows[1].w, joint.rows[2].w);
    // The cofactors: the inverse transpose without the division, so an uneven scale is right too.
    moved.normal = unit_or(float3(dot(cross(y, z), normal), dot(cross(z, x), normal),
                                  dot(cross(x, y), normal)), normal);
    moved.tangent = unit_or(float3(dot(x, tangent), dot(y, tangent), dot(z, tangent)), tangent);
    return moved;
}
