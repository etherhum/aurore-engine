// samples/scene_demo's minimal unlit shader (spec 0011-scene-system T007).
// Flat-shaded per-object color, no lighting/texturing - this sample's
// purpose is to prove Scene/hierarchy/WorldTransform/save-load, not to
// exercise materials/PBR (those are already proven by pbr_demo).

struct PushConstants {
    float4x4 model_view_projection;
    float4 color;
};

[[vk::push_constant]]
PushConstants pc;

[shader("fragment")] float4 main() : SV_Target {
    return pc.color;
}
