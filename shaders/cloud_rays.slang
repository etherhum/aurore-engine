// cloud_rays.slang - what the clouds' march, their history and the post pass agree on (ADR-0055): the
// half-resolution pixels and how far the scene's surface is behind them. Included, never compiled
// alone.

// Clouds fade into the sky between these distances (m): the haze volume ends at the first. A pixel
// without a surface counts as one at the second.
static const float kCloudFadeStart = 32000.0;
static const float kCloudFadeEnd = 80000.0;

// The pixels of a 2 x 2 in the order they are marched: the second is across from the first.
static const uint2 kCloudQuadOrder[4] = { uint2(0, 0), uint2(1, 1), uint2(1, 0), uint2(0, 1) };

uint2 cloud_half_size(uint2 scene_size) {
    return (scene_size + 1) / 2;
}

// Where a half-resolution pixel lies on the scene, in [0, 1].
float2 cloud_pixel_uv(uint2 pixel, uint2 scene_size) {
    return (float2(pixel) * 2.0 + 1.0) / float2(scene_size);
}

// The scene's surface (m) behind a half-resolution pixel: the farthest of the pixels it covers.
// `along` is the part of the ray's length that is view depth.
float cloud_surface_distance(DepthTexture2D scene_depth, uint2 pixel, uint2 scene_size,
                             float depth_scale, float depth_offset, float along) {
    float depth = 1.0; // reverse-Z: 0 is no surface
    for (uint i = 0; i < 4; ++i) {
        const uint2 texel = min(pixel * 2 + uint2(i & 1, i >> 1), scene_size - 1);
        depth = min(depth, scene_depth.Load(int3(int2(texel), 0)));
    }
    return depth > 0.0 ? min(depth_scale / (depth + depth_offset) / along, kCloudFadeEnd)
                       : kCloudFadeEnd;
}

// Whether two surfaces are near enough to each other to have the same clouds in front of them.
bool cloud_same_surface(float a, float b) {
    return min(a, b) > max(a, b) * 0.85;
}
