// The alpha test shared by the lit fragment stage (textured_mesh.frag.slang) and the alpha-tested
// shadow caster (shadow_alpha.frag.slang), 0038:T001 (ADR-0037 section 2 and its 0038:T001
// amendment). The record is MaterialParams of layouts/material.slang, read from the scene block's
// table. The includer includes bindless.slang before this file.
import layouts.material;

// The mip level the hardware samples `texture_index` at for `uv` (from the screen derivatives of
// the texel coordinates), at least 0.
float alpha_mip_level(uint texture_index, float2 uv) {
    const float2 texel = uv * texture_size(texture_index);
    const float2 dx = ddx(texel);
    const float2 dy = ddy(texel);
    const float footprint = max(dot(dx, dx), dot(dy, dy));
    return max(0.5 * log2(max(footprint, 1e-8)), 0.0);
}

// Mip sharpening for cut-out alpha (B. Golus, "Anti-aliased Alpha Test", 2017): averaging alpha
// in the mip chain shrinks the region above the cutoff, so leaves thin out and vanish at distance.
// Scaling the sampled alpha up by a quarter per mip level keeps their coverage close to the base
// level's, for any texture and any cutoff (ADR-0037's 0038:T001 amendment).
static const float kAlphaMipScale = 0.25;

float sharpened_alpha(float alpha, uint texture_index, float2 uv) {
    return alpha * (1.0 + alpha_mip_level(texture_index, uv) * kAlphaMipScale);
}

// Whether a masked material keeps this fragment: the sharpened alpha reaches the cutoff. Opaque
// materials always keep it. The caller samples `alpha` in uniform control flow.
bool passes_alpha_test(MaterialParams material, float alpha, uint texture_index, float2 uv) {
    if ((material.flags & kMaterialFlagAlphaMask) == 0u) {
        return true;
    }
    return sharpened_alpha(alpha, texture_index, uv) >= material.alpha_cutoff;
}
