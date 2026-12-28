// leaves.frag.slang - a leaf in the light of the scene's other surfaces (ADR-0056 Decision 5):
// lit_common.slang's sun, shadows, sky, lamps and wetness, and the sun through it from behind. Its
// midrib and side veins are computed, so it needs no texture.
//
// ENABLE_SHADOWS and SPOT_SHADOWS as in lit_common.slang. No entity id: picking sees what is behind
// a leaf.
#define DEBUG_HEATMAP 0
#include "lit_common.slang"
import layouts.leaves;
#include "leaves.slang"

static const float kVeinPairs = 7.0;

// How much of a pixel shows a vein, [0, 1].
float veins(float2 place) {
    const float side = abs(place.y);
    const float along = (place.x - 0.35 * side) * kVeinPairs;
    const float apart = abs(frac(along) - 0.5) * 2.0; // 1 on a side vein
    const float width = fwidth(along);
    const float side_vein = smoothstep(0.75, 1.0, apart) * saturate(1.0 - 1.5 * width);
    const float midrib = saturate(1.0 - side * 9.0) * saturate(1.0 - 3.0 * fwidth(place.y));
    return max(midrib, 0.6 * side_vein);
}

[shader("fragment")] float4 main(LeafVertex input) : SV_Target {
    const float3 albedo = input.color * lerp(1.0, 1.5, veins(input.place));
    if (pc.material_index == kLeavesUnlit) {
        return float4(albedo, kDisplayReferredAlpha);
    }
    float3 normal = normalize(input.world_normal);
    if (dot(normal, pc.camera_position.xyz - input.world_position) < 0.0) {
        normal = -normal; // its other side
    }
    LitSurface surface;
    surface.world_position = input.world_position;
    surface.geometric_normal = normal;
    surface.normal = normal;
    surface.albedo = albedo;
    surface.perceptual_roughness = 0.65;
    surface.metallic = 0.0;
    surface.occlusion = 1.0;
    surface.translucency = 0.5;
    return shade_surface(surface, input.position);
}
