struct PushConstants {
    float4x4 model_view_projection;
    float4 color;
    uint entity_index;
    uint entity_generation;
};

[[vk::push_constant]]
PushConstants pc;

struct FragmentOutput {
    float4 color : SV_Target0;
    uint2 entity : SV_Target1;
};

[shader("fragment")] FragmentOutput main() {
    FragmentOutput output;
    output.color = pc.color;
    output.entity = uint2(pc.entity_index, pc.entity_generation);
    return output;
}
