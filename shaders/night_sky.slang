// night_sky.slang - the moon's disc and the stars behind the air (ADR-0059 Decisions 3 and 4). Included,
// never compiled alone. Everything is in lux and cd/m2: by day the sky outshines both.

// The full moon's illuminance as a part of the sun's: lighting::kFullMoonIlluminance.
static const float kFullMoonIlluminance = 2.49e-6;
// How far past the terminator the ground is in full light, as a cosine: the moon's rough surface
// darkens little towards its edge.
static const float kMoonFullLight = 0.35;

// The stars: one at most in each cell of a cube around the camera. A share of the cells has one, by the
// solid angle that it covers, which makes about 8500 stars up to magnitude 6.5, as many as an eye finds.
static const float kStarCells = 64.0; // along a face's edge
static const float kStarShare = 0.66;
static const float kStarFaintest = 6.5;
static const float kStarBrightest = -1.5;
static const float kStarsPerMagnitude = 0.5; // the decades by which their number grows
static const float kStarIlluminance = 2.54e-6; // lux, of magnitude 0
// The radius of a star's image in pixels (one standard deviation): wide enough that its light stays
// the same while it moves over the pixels.
static const float kStarRadius = 0.8;
// A star keeps this part of a cell away from the edges of its face, where the next one cannot see it.
static const float kStarMargin = 0.15;

// The moon along `ray`: its luminance (rgb) and how much of the sky it hides (a). `pixel` is a pixel's
// size in radians. The sun lights the side that faces it.
float4 moon_disc(float3 ray, float3 to_moon, float3 to_sun, float3 sun_illuminance,
                 float angular_radius, float pixel) {
    const float along = dot(ray, to_moon);
    if (along <= 0.0) {
        return float4(0.0, 0.0, 0.0, 0.0);
    }
    const float3 across = (ray - to_moon * along) / angular_radius;
    const float distance2 = dot(across, across);
    const float edge = pixel / angular_radius;
    const float coverage = saturate((1.0 - sqrt(distance2)) / edge + 0.5);
    if (!(coverage > 0.0)) {
        return float4(0.0, 0.0, 0.0, 0.0);
    }
    const float3 normal = across - to_moon * sqrt(max(1.0 - distance2, 0.0));
    const float lit = smoothstep(-0.5 * edge, kMoonFullLight + 0.5 * edge, dot(normal, to_sun));
    const float3 luminance = sun_illuminance * (kFullMoonIlluminance /
                                                (3.14159265 * angular_radius * angular_radius));
    return float4(luminance * (lit * coverage), coverage);
}

// Four numbers in [0, 1) of a cell.
float4 star_numbers(uint3 cell) {
    uint4 v = uint4(cell, cell.x + 1031u * cell.y + 77773u * cell.z);
    v = v * 1664525u + 1013904223u; // pcg4d
    v.x += v.y * v.w;
    v.y += v.z * v.x;
    v.z += v.x * v.y;
    v.w += v.y * v.z;
    v ^= v >> 16u;
    v.x += v.y * v.w;
    v.y += v.z * v.x;
    v.z += v.x * v.y;
    v.w += v.y * v.z;
    return float4(v >> 8u) / 16777216.0;
}

// `v` in the frame that the quaternion `q` turns into the world's.
float3 into_star_frame(float4 q, float3 v) {
    return v - 2.0 * cross(q.xyz, q.w * v - cross(q.xyz, v));
}

// The luminance of the stars in the pixel along `ray`, which `dx` and `dy` lead to its neighbours.
float3 star_light(float4 frame_rotation, float3 world_ray, float3 world_dx, float3 world_dy) {
    const float3 ray = into_star_frame(frame_rotation, world_ray);
    const float3 dx = into_star_frame(frame_rotation, world_dx);
    const float3 dy = into_star_frame(frame_rotation, world_dy);
    const float3 size = abs(ray);
    const uint axis = size.x >= size.y && size.x >= size.z ? 0u : size.y >= size.z ? 1u : 2u;
    const float3 turned = axis == 0u ? ray.yzx : axis == 1u ? ray.zxy : ray.xyz; // the axis is z
    const float side = turned.z < 0.0 ? -1.0 : 1.0;
    const uint face = axis * 2u + (side < 0.0 ? 1u : 0u);
    const float2 at = (turned.xy / abs(turned.z) * 0.5 + 0.5) * kStarCells;
    const float per_x = 1.0 / max(dot(dx, dx), 1e-20);
    const float per_y = 1.0 / max(dot(dy, dy), 1e-20);
    const float pixel = max(length(cross(dx, dy)), 1e-20); // sr

    float3 light = float3(0.0, 0.0, 0.0);
    const float2 first = floor(at - 0.5);
    for (uint i = 0; i < 4; ++i) {
        const float2 cell = first + float2(float(i & 1u), float(i >> 1u));
        if (any(cell < 0.0) || any(cell >= kStarCells)) {
            continue;
        }
        const float4 numbers = star_numbers(uint3(uint2(cell), face));
        const float2 place = clamp(cell + numbers.xy, kStarMargin, kStarCells - kStarMargin) /
                                 kStarCells * 2.0 -
                             1.0;
        const float flat = 1.0 + dot(place, place);
        if (numbers.z >= kStarShare / (flat * sqrt(flat))) {
            continue;
        }
        const float3 local = float3(place, side) / sqrt(flat);
        const float3 star = axis == 0u ? local.zxy : axis == 1u ? local.yzx : local;
        const float3 offset = star - ray;
        const float2 pixels = float2(dot(offset, dx) * per_x, dot(offset, dy) * per_y);
        const float image = exp(-0.5 * dot(pixels, pixels) / (kStarRadius * kStarRadius)) /
                            (2.0 * 3.14159265 * kStarRadius * kStarRadius);
        const float magnitude =
            max(kStarFaintest + log2(max(numbers.w, 1e-7)) * 0.30103 / kStarsPerMagnitude,
                kStarBrightest);
        // From orange to blue, most of them near white.
        const float warmth = frac(numbers.z * 977.0) * 2.0 - 1.0;
        const float3 color =
            lerp(float3(1.0, 1.0, 1.0),
                 warmth > 0.0 ? float3(1.25, 0.95, 0.65) : float3(0.8, 1.0, 1.5), warmth * warmth);
        light += color * (kStarIlluminance * exp2(-1.3287712 * magnitude) * image / pixel);
    }
    return light;
}
