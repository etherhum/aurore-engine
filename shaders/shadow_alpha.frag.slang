// Alpha-tested shadow caster, fragment stage (0038:T001, ADR-0037 section 2): a masked material's
// cut-out texels cast no shadow. Depth only: no colour output, the fragment either survives (its
// depth is written) or is discarded. The alpha is the material's base-colour sample (or the draw's
// push-constant texture) times its albedo alpha, mip-sharpened and compared with its cutoff exactly
// as the lit stage does; the editor's instance tint is not applied (it is white for materials).

struct PushConstants {
    float4x4 view_projection;
    uint material_index;
    uint bindless_texture_index;
};

[[vk::push_constant]]
PushConstants pc;

static const uint kInvalidBindlessIndex = 0xFFFFFFFFu;

[[vk::binding(0, 0)]]
Sampler2D textures[];

#include "material_params.slang"

[shader("fragment")] void main(float2 uv : TEXCOORD0) {
    const MaterialParams material = materials[NonUniformResourceIndex(pc.material_index)];
    const uint texture_index = material.base_color_texture != kInvalidBindlessIndex
                                   ? material.base_color_texture
                                   : pc.bindless_texture_index;
    const float alpha =
        textures[NonUniformResourceIndex(texture_index)].Sample(uv).a * material.albedo.a;
    if (!passes_alpha_test(material, alpha, texture_index, uv)) {
        discard;
    }
}
