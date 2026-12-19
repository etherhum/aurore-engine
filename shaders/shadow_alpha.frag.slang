// Alpha-tested shadow caster, fragment stage (0038:T001, ADR-0037 section 2): a masked material's
// cut-out texels cast no shadow. Depth only: no colour output, the fragment either survives (its
// depth is written) or is discarded. The alpha is the material's base-colour sample (or the draw's
// push-constant texture) times its albedo alpha, mip-sharpened and compared with its cutoff exactly
// as the lit stage does; the editor's instance tint is not applied (it is white for materials).

import layouts.material;
import layouts.shadows;
[[vk::push_constant]]
ShadowAlphaPushConstants pc;

#include "scene_block.slang"
#include "bindless.slang"
#include "material_params.slang"

[shader("fragment")] void main(float2 uv : TEXCOORD0) {
    const MaterialParams material = scene.materials[pc.material_index];
    const uint texture_index = material.base_color_texture != kInvalidBindlessIndex
                                   ? material.base_color_texture
                                   : pc.bindless_texture_index;
    const float alpha = sample_texture(texture_index, uv).a * material.albedo.a;
    if (!passes_alpha_test(material, alpha, texture_index, uv)) {
        discard;
    }
}
