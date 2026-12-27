// cover_view.frag.slang - the debug view of the map from above (0053:T003), drawn by
// environment_background.vert.slang in place of the scene: x to the right, z down. Grey is the
// height, from 16 m below `height` (black) to 16 m above it (white); blue has no surface.
#include "cover.slang"

struct PassResources {
    Texture2D<float> cover_map;
};

ParameterBlock<PassResources> pass;

[[vk::push_constant]]
CoverViewPushConstants pc;

static const float kShownHeight = 32.0;

[shader("fragment")] float4 main(float4 position : SV_Position) : SV_Target {
    const float side = min(pc.screen_size.x, pc.screen_size.y);
    const float2 offset = (position.xy - 0.5 * pc.screen_size) / side;
    if (any(abs(offset) >= 0.5)) {
        return float4(0.0, 0.0, 0.0, 1.0);
    }
    const float2 place = pc.cover.center + offset / pc.cover.inverse_extent;
    const float height = cover_height(pc.cover, pass.cover_map, place);
    if (height <= pc.cover.top - pc.cover.depth_range) {
        return float4(0.0, 0.0, 0.25, 1.0);
    }
    return float4(saturate((height - pc.height) / kShownHeight + 0.5).xxx, 1.0);
}
