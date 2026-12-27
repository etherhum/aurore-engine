// cover.slang - reads the map from above (ADR-0056 Decision 3; the C++ twin is
// scene_renderer/cover_logic.hpp). Included, never compiled alone.
import layouts.cover;

// The height of the highest surface over or under `place` (world x and z), or the map's lowest
// height where there is none, outside the map and without a map.
float cover_height(CoverParams params, Texture2D<float> map, float2 place) {
    const float bottom = params.top - params.depth_range;
    const float2 uv = (place - params.center) * params.inverse_extent + 0.5;
    if ((params.flags & kCoverReadable) == 0u || any(uv < 0.0) || any(uv >= 1.0)) {
        return bottom;
    }
    return params.top - params.depth_range * map.Load(int3(int2(uv * float(params.size)), 0));
}
