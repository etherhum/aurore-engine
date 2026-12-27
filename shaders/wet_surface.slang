// wet_surface.slang - what the rain does to a lit surface (ADR-0056 Decision 6): the open ones get
// darker and smoother. Included, never compiled alone.
//
// The change of the material follows Lagarde, "Water drop 2b/3b" (research.md of 0053): water fills
// the pores of a rough surface, which then keeps more of the light, and lies as a smooth film on
// every surface. Metals and smooth surfaces have no pores.
import layouts.cover;

// The openness is read from a grid of this many places along the map at every quality (12.5 cm
// apart), so that the soft border is as wide everywhere. The map moves by whole cells.
static const uint kOpennessCells = 512;
// A surface up to this far (m) under the map's highest one is itself the highest: the bias of the
// slopes and of the terrain's coarser levels, and the depth of a crown that the rain wets.
static const float kOpenDepth = 0.2;
static const float kOpenDepthLeaves = 1.0;
// The map ends 30 m or more from the camera. Beyond the fade all counts as open.
static const float kOpennessFadeStart = 22.0;
static const float kOpennessFadeEnd = 30.0;

// How much of the sky over a place is open, [0, 1], with a border about 0.4 m wide.
float rain_openness(CoverParams cover, Texture2D<float> map, float3 position, float open_depth) {
    if ((cover.flags & kCoverReadable) == 0u) {
        return 1.0;
    }
    const float2 place =
        ((position.xz - cover.center) * cover.inverse_extent + 0.5) * float(kOpennessCells);
    const float2 cell = floor(place);
    const float2 f = place - cell;
    // The quadratic B-spline of the 3 x 3 cells around it.
    const float2 weights[3] = { 0.5 * (1.0 - f) * (1.0 - f), 0.5 + f * (1.0 - f), 0.5 * f * f };
    // The depth of the lowest surface that still counts as the highest.
    const float open_limit = (cover.top - position.y - open_depth) / cover.depth_range;
    const int texels = int(cover.size / kOpennessCells);
    float open = 0.0;
    for (int z = 0; z < 3; ++z) {
        for (int x = 0; x < 3; ++x) {
            const int2 at = int2(cell) + int2(x - 1, z - 1);
            const bool inside = all(at >= 0) && all(at < int(kOpennessCells));
            if (!inside || map.Load(int3(at * texels + texels / 2, 0)) >= open_limit) {
                open += weights[x].x * weights[z].y;
            }
        }
    }
    return open;
}

// How wet a surface is, [0, 1]. A leaf shows either side, so its normal does not count.
float surface_wetness(CoverParams cover, Texture2D<float> map, float3 position, float3 normal,
                      bool leaf, float3 camera) {
    // Walls get half of the rain, and what faces down none.
    const float facing = leaf ? 1.0 : saturate(0.5 + 0.75 * normal.y);
    if (facing <= 0.0) {
        return 0.0;
    }
    const float2 apart = abs(position.xz - camera.xz);
    const float away = smoothstep(kOpennessFadeStart, kOpennessFadeEnd, max(apart.x, apart.y));
    float open = 1.0;
    if (away < 1.0) {
        // Beside a wall, not on its own edge in the map.
        const float3 beside = leaf ? position : position + normal * 0.2;
        open = rain_openness(cover, map, beside, leaf ? kOpenDepthLeaves : kOpenDepth);
        open = lerp(open, 1.0, away);
    }
    return cover.wetness * facing * open;
}

// The part of its diffuse colour that a surface keeps. A leaf's wax lets little water in.
float wet_albedo_share(float wet, float perceptual_roughness, float metallic, bool leaf) {
    const float porosity = saturate((perceptual_roughness - 0.4) / 0.4) * (1.0 - metallic);
    return lerp(1.0, leaf ? 0.8 : 0.5, wet * porosity);
}

float wet_roughness(float wet, float perceptual_roughness, bool leaf) {
    return perceptual_roughness * lerp(1.0, leaf ? 0.8 : 0.6, wet);
}
