// cloud_common.slang - the clouds' noise, shape and layer geometry on the GPU (ADR-0055). Included
// (never compiled alone) by every pass that makes or reads them. Each function mirrors its CPU
// reference in engine/lighting/src/clouds.cpp (the test oracle) and keeps its name, so a change here
// needs the same change there.
import layouts.clouds;

// The map repeats after this many metres, and the two noises a whole number of times in it, so the
// drift may wrap at kCloudMapExtent without a seam.
static const float kCloudMapExtent = 32000.0;
static const float kCloudShapeExtent = 4000.0;
static const float kCloudDetailExtent = 500.0;
// How much of a cloud the shape noise and the detail noise may carve away.
static const float kCloudShapeCarve = 0.7;
static const float kCloudDetailCarve = 0.7;
// The detail noise again, this many times finer, and its part in the whole.
static const float kCloudFineScale = 4.0;
static const float kCloudFineWeight = 0.3;
// Where nearly all values of the two noises lie.
static const float2 kCloudShapeRange = float2(0.7, 0.95);
static const float2 kCloudDetailRange = float2(0.25, 0.7);
// How fast the extinction rises from the edge of a cloud to its heart.
static const float kCloudEdgeSharpness = 2.5;
// The width of a cloud's border in the map, as a part of the noise's range. No more than the
// coverage, so that few clouds are small ones and not faint ones.
static const float kCloudMapBorder = 0.35;
// Turns the sum of the map's noise into an even spread over [0, 1].
static const float kCloudMapSpread = 5.5;
// The thin clouds are one flat layer at this height (m).
static const float kCloudThinHeight = 8000.0;
// Their look: the optical depth of the thickest, and of their streaks how far they turn
// (radians), how long they are (a part of the map), and their contrast.
static const float kCloudThinDepth = 0.4;
static const float kCloudThinTurn = 0.9;
static const float kCloudThinStreak = 0.12;
static const float kCloudThinContrast = 1.3;
static const int kCloudThinSamples = 24;
// The width of their border, as kCloudMapBorder but the same for every coverage: few are faint ones.
// How far the streaks fray it.
static const float kCloudThinBorder = 0.7;
static const float kCloudThinFray = 0.5;

float cloud_remap(float value, float low, float high) {
    return saturate((value - low) / max(high - low, 1e-4));
}

// The hash of a lattice cell, wrapped to `period` cells.
uint cloud_hash(int3 cell, uint period, uint seed) {
    const int p = int(period);
    const uint x = uint(((cell.x % p) + p) % p);
    const uint y = uint(((cell.y % p) + p) % p);
    const uint z = uint(((cell.z % p) + p) % p);
    uint h = x * 0x8da6b343u + y * 0xd8163841u + z * 0xcb1ab31fu + seed * 0x9e3779b9u;
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return h;
}

// The dot product of `offset` with one of the twelve edge directions of a cube.
float cloud_gradient(uint hash, float3 offset) {
    const uint h = hash & 15u;
    const float u = h < 8u ? offset.x : offset.y;
    const float v = h < 4u ? offset.y : (h == 12u || h == 14u ? offset.x : offset.z);
    return ((h & 1u) != 0u ? -u : u) + ((h & 2u) != 0u ? -v : v);
}

// Tiling gradient noise, about [-1, 1], at `p` in cells.
float cloud_perlin(float3 p, uint period, uint seed) {
    const float3 base = floor(p);
    const float3 f = p - base;
    const int3 cell = int3(base);
    const float3 t = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    float corners[8];
    [unroll]
    for (int i = 0; i < 8; ++i) {
        const int3 corner = int3(i & 1, (i >> 1) & 1, i >> 2);
        corners[i] = cloud_gradient(cloud_hash(cell + corner, period, seed), f - float3(corner));
    }
    const float near_z = lerp(lerp(corners[0], corners[1], t.x), lerp(corners[2], corners[3], t.x), t.y);
    const float far_z = lerp(lerp(corners[4], corners[5], t.x), lerp(corners[6], corners[7], t.x), t.y);
    return lerp(near_z, far_z, t.z);
}

// Tiling cellular noise in [0, 1], 1 at the point that each cell holds.
float cloud_worley(float3 p, uint period, uint seed) {
    const float3 base = floor(p);
    const float3 f = p - base;
    const int3 cell = int3(base);
    float nearest = 1.0; // squared
    for (int z = -1; z <= 1; ++z) {
        for (int y = -1; y <= 1; ++y) {
            for (int x = -1; x <= 1; ++x) {
                const uint h = cloud_hash(cell + int3(x, y, z), period, seed);
                const float3 point =
                    float3(h & 1023u, (h >> 10) & 1023u, (h >> 20) & 1023u) / 1023.0;
                const float3 offset = float3(x, y, z) + point - f;
                nearest = min(nearest, dot(offset, offset));
            }
        }
    }
    return 1.0 - sqrt(nearest);
}

// Three octaves of each, from `period` cells per tile, at `p` in [0, 1) of the tile.
float cloud_worley_octaves(float3 p, uint period, uint seed) {
    return cloud_worley(p * float(period), period, seed) * 0.625 +
           cloud_worley(p * float(period * 2u), period * 2u, seed + 1u) * 0.25 +
           cloud_worley(p * float(period * 4u), period * 4u, seed + 2u) * 0.125;
}

float cloud_perlin_octaves(float3 p, uint period, uint seed) {
    const float sum = cloud_perlin(p * float(period), period, seed) +
                      cloud_perlin(p * float(period * 2u), period * 2u, seed + 1u) * 0.5 +
                      cloud_perlin(p * float(period * 4u), period * 4u, seed + 2u) * 0.25;
    return saturate(0.5 + 0.5 * sum);
}

// A texel of the shape noise: r is gradient noise swollen into cells, the others cells that get
// finer. `p` in [0, 1) of the tile.
float4 cloud_shape_texel(float3 p) {
    const float cells = cloud_worley_octaves(p, 4u, 11u);
    const float smooth_noise = cloud_perlin_octaves(p, 4u, 17u);
    return float4(cells + smooth_noise * (1.0 - cells), cells, cloud_worley_octaves(p, 8u, 23u),
                  cloud_worley(p * 32.0, 32u, 29u));
}

// A texel of the detail noise.
float4 cloud_detail_texel(float3 p) {
    return float4(cloud_worley(p * 2.0, 2u, 31u), cloud_worley(p * 4.0, 4u, 37u),
                  cloud_worley(p * 8.0, 8u, 41u), 1.0);
}

// The noise of a map texel, spread so that a part `u` of the map lies below about u.
float cloud_map_noise(float2 p, uint period, uint seed) {
    const float3 point = float3(p, 0.0);
    const float sum = cloud_perlin(point * float3(float(period), float(period), 1.0), period, seed) +
                      cloud_perlin(point * float3(float(period * 2u), float(period * 2u), 1.0),
                                   period * 2u, seed + 1u) * 0.5 +
                      cloud_perlin(point * float3(float(period * 4u), float(period * 4u), 1.0),
                                   period * 4u, seed + 2u) * 0.25 +
                      cloud_perlin(point * float3(float(period * 8u), float(period * 8u), 1.0),
                                   period * 8u, seed + 3u) * 0.125;
    return 1.0 / (1.0 + exp(-kCloudMapSpread * sum));
}

// How much cloud the map holds where the noise is `noise`, for a coverage: 0 outside, 1 in a heart.
float cloud_map_density(float noise, float coverage) {
    const float border = max(min(kCloudMapBorder, coverage), 1e-4);
    return saturate((noise - 1.0 + coverage * (1.0 + border)) / border);
}

// A texel of the map: r the low layer, g the high one. `p` in [0, 1) of the tile.
float2 cloud_map_texel(float2 p, float2 coverage) {
    return float2(cloud_map_density(cloud_map_noise(p, 9u, 43u), coverage.x),
                  cloud_map_density(cloud_map_noise(p, 16u, 53u), coverage.y));
}

// A texel of the thin clouds' pattern: r the noise that says where they lie, spread as the map's, and
// g their streaks: a fine noise averaged along a direction that slowly turns. `p` in [0, 1) of the
// tile.
float2 cloud_thin_texel(float2 p) {
    const float turn = cloud_perlin(float3(p * 2.0, 0.0), 2u, 61u) * kCloudThinTurn;
    const float2 along = float2(cos(turn), sin(turn));
    float sum = 0.0;
    for (int i = 0; i < kCloudThinSamples; ++i) {
        const float part = (float(i) + 0.5) / float(kCloudThinSamples) - 0.5;
        const float2 there = p + along * (part * kCloudThinStreak);
        sum += cloud_perlin(float3(there * 14.0, 0.0), 14u, 67u) +
               cloud_perlin(float3(there * 36.0, 0.0), 36u, 71u) * 0.8 +
               cloud_perlin(float3(there * 88.0, 0.0), 88u, 73u) * 0.6;
    }
    return float2(cloud_map_noise(p, 5u, 59u),
                  saturate(0.5 + sum * (kCloudThinContrast / float(kCloudThinSamples))));
}

// The optical depth, straight through, of the thin clouds where the pattern is `texel`.
float cloud_thin_depth(float2 texel, float coverage) {
    const float noise = saturate(texel.r + (texel.g - 0.5) * kCloudThinFray);
    const float amount = saturate((noise - 1.0 + coverage * (1.0 + kCloudThinBorder)) / kCloudThinBorder);
    return kCloudThinDepth * amount * amount * lerp(0.3, 1.0, texel.g);
}

// How high a kind of cloud reaches in its layer, in (0, 1].
float cloud_top(float kind) {
    return kind < 0.5 ? lerp(0.25, 0.65, kind * 2.0) : lerp(0.65, 1.0, kind * 2.0 - 1.0);
}

// How much of a layer's kind of cloud there is at height h, 0 at its base and 1 at its top.
float cloud_profile(float kind, float h) {
    const float r = h / cloud_top(kind);
    if (!(r > 0.0 && r < 1.0)) {
        return 0.0;
    }
    return saturate(r * 8.0) * (1.0 - r * r);
}

// The cloud left of `amount` (map times profile) once the shape noise has carved it, in [0, 1].
float cloud_carve_shape(float amount, float4 shape) {
    const float cells = shape.g * 0.625 + shape.b * 0.25 + shape.a * 0.125;
    const float swollen = cloud_remap(shape.r, cells - 1.0, 1.0);
    const float noise = cloud_remap(swollen, kCloudShapeRange.x, kCloudShapeRange.y);
    return cloud_remap(amount, (1.0 - noise) * kCloudShapeCarve, 1.0);
}

// The same for the detail noise at the edges: wisps at the base, billows above.
float cloud_carve_detail(float amount, float4 detail, float h) {
    const float sum = detail.r * 0.625 + detail.g * 0.25 + detail.b * 0.125;
    const float cells = cloud_remap(sum, kCloudDetailRange.x, kCloudDetailRange.y);
    const float carve = lerp(cells, 1.0 - cells, saturate(h * 8.0)) * kCloudDetailCarve;
    return cloud_remap(amount, carve * (1.0 - amount), 1.0);
}

// The height (m) of a point `offset` from the camera, whose height is `camera_height`, above a
// planet of `radius`: the form that keeps metres at the planet's scale.
float cloud_altitude(float3 offset, float camera_height, float radius) {
    const float y = camera_height + offset.y;
    const float flat = dot(offset.xz, offset.xz);
    return (flat + y * (y + 2.0 * radius)) / (sqrt(flat + (radius + y) * (radius + y)) + radius);
}

// Where a ray from `camera_height` meets the sphere `height` above the planet: the two distances,
// or false. `rise` is the ray's vertical part.
bool cloud_shell_hits(float camera_height, float rise, float height, float radius, out float2 hits) {
    const float b = (radius + camera_height) * rise;
    const float c = (camera_height - height) * (2.0 * radius + camera_height + height);
    const float discriminant = b * b - c;
    hits = float2(-1.0, -1.0);
    if (discriminant < 0.0) {
        return false;
    }
    const float q = -(b + (b < 0.0 ? -1.0 : 1.0) * sqrt(discriminant));
    if (q == 0.0) {
        hits = float2(0.0, 0.0);
        return true;
    }
    const float t0 = q;
    const float t1 = c / q;
    hits = float2(min(t0, t1), max(t0, t1));
    return true;
}

// The first stretch of a ray between the heights `low` and `high`: its start and end, or an end that
// is not after the start.
float2 cloud_layer_span(float camera_height, float rise, float low, float high, float radius) {
    float2 outer;
    float2 inner;
    if (!cloud_shell_hits(camera_height, rise, high, radius, outer) || outer.y <= 0.0) {
        return float2(0.0, 0.0);
    }
    const bool meets_inner = cloud_shell_hits(camera_height, rise, low, radius, inner);
    if (camera_height < low) {
        return float2(max(inner.y, 0.0), outer.y);
    }
    return float2(max(outer.x, 0.0), meets_inner && inner.x > 0.0 ? inner.x : outer.y);
}

// The stretch, start and end in metres, over which a line through a point at `height` rises from the
// height `low` to `high`. It may lie behind the point. Of a line that never sinks to `low`, from its
// lowest point. The end is not after the start when there is none.
float2 cloud_rising_span(float height, float rise, float low, float high, float radius) {
    float2 outer;
    float2 inner;
    if (!cloud_shell_hits(height, rise, high, radius, outer)) {
        return float2(0.0, 0.0);
    }
    return float2(cloud_shell_hits(height, rise, low, radius, inner) ? inner.y
                                                                     : 0.5 * (outer.x + outer.y),
                  outer.y);
}

// The images and the record that a cloud lookup reads.
struct CloudImages {
    CloudParams params;
    Texture2D<float4> map;
    Texture3D<float4> shape;
    Texture3D<float4> detail;
    SamplerState linear_repeat;
};

// The extinction (1/m) at `position`, at `altitude` above the planet. Without the detail noise it is
// a little denser and cheaper, for the light that a cloud keeps from another.
float cloud_extinction(CloudImages images, float3 position, float altitude, bool with_detail) {
    const CloudParams params = images.params;
    const float3 p = float3(position.x, altitude, position.z) - params.drift;
    const float2 heights = (altitude - params.base_height) * params.inverse_thickness;
    const float2 profiles = float2(cloud_profile(params.kind.x, heights.x),
                                   cloud_profile(params.kind.y, heights.y));
    if (max(profiles.x, profiles.y) <= 0.0) {
        return 0.0;
    }
    const float2 amounts =
        images.map.SampleLevel(images.linear_repeat, p.xz / kCloudMapExtent, 0.0).rg * profiles;
    if (max(amounts.x, amounts.y) <= 0.0) {
        return 0.0;
    }
    const float4 shape =
        images.shape.SampleLevel(images.linear_repeat, p / kCloudShapeExtent, 0.0);
    float2 carved = float2(cloud_carve_shape(amounts.x, shape), cloud_carve_shape(amounts.y, shape));
    if (max(carved.x, carved.y) <= 0.0) {
        return 0.0;
    }
    if (with_detail) {
        const float3 at = p / kCloudDetailExtent;
        const float4 detail =
            lerp(images.detail.SampleLevel(images.linear_repeat, at, 0.0),
                 images.detail.SampleLevel(images.linear_repeat, at * kCloudFineScale, 0.0),
                 kCloudFineWeight);
        carved = float2(cloud_carve_detail(carved.x, detail, heights.x),
                        cloud_carve_detail(carved.y, detail, heights.y));
    }
    const float2 dense = saturate(carved * kCloudEdgeSharpness);
    return min(dense.x + dense.y, 1.0) * params.density;
}
