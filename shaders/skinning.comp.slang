// skinning.comp.slang - writes the moved vertices of one mesh in the layout of its stored streams, so
// every later pass draws them like any mesh (ADR-0057 Decision 4).
import layouts.packed;
#include "skinning.slang"

struct PassResources {
    StructuredBuffer<PackedFloat3> positions;
    StructuredBuffer<SkinningAttributes> attributes;
    StructuredBuffer<SkinningWeights> weights;
    StructuredBuffer<SkinningJoint> joints; // of every moved mesh of the frame
    RWStructuredBuffer<PackedFloat3> moved_positions;
    RWStructuredBuffer<SkinningAttributes> moved_attributes;
};

ParameterBlock<PassResources> pass;

[[vk::push_constant]]
SkinningPushConstants pc;

PackedFloat3 packed(float3 value) {
    PackedFloat3 result;
    result.x = value.x;
    result.y = value.y;
    result.z = value.z;
    return result;
}

[shader("compute")]
[numthreads(kSkinningGroupSize, 1, 1)]
void main(uint3 id : SV_DispatchThreadID) {
    const uint index = id.x;
    if (index >= pc.vertex_count) {
        return;
    }
    SkinningAttributes attributes = pass.attributes[index];
    const SkinningJoint joint = blend_joints(pass.joints, pc.first_joint, pass.weights[index]);
    const float3 tangent =
        float3(attributes.tangent[0], attributes.tangent[1], attributes.tangent[2]);
    const MovedVertex moved =
        move_vertex(joint, pass.positions[index].xyz, attributes.normal.xyz, tangent);
    attributes.normal = packed(moved.normal);
    attributes.tangent[0] = moved.tangent.x;
    attributes.tangent[1] = moved.tangent.y;
    attributes.tangent[2] = moved.tangent.z;
    pass.moved_positions[index] = packed(moved.position);
    pass.moved_attributes[index] = attributes;
}
