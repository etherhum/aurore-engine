// wind.slang - the shared wind bending of the plants (ADR-0037 section 5, 0038:T003a). Included
// (never compiled alone) by the FOLIAGE = 1 vertex stages (textured_mesh.vert.slang,
// shadow_depth.vert.slang, shadow_alpha.vert.slang), so the lit, entity-id and shadow passes move
// every vertex identically and the shadows stay attached.
//
// The C++ mirror is aurore::scene_renderer::wind_bend / wind_phase / foliage_flexibility
// (scene_renderer/vegetation_logic.cpp), tested window-free; the constants below must match its
// own. Every frequency is a multiple of 1/16 Hz so the wind clock's wrap (kWindPeriodSeconds) is
// seamless.

static const float kWindTwoPi = 6.28318530718;
static const float kWindSwayFrequency = 0.375;
static const float kWindSwayAmount = 0.35;
static const float kWindGustFrequency = 0.125;
static const float kWindGustWavelength = 24.0;
static const float kWindDetailFrequency = 1.5;
static const float kWindBendScale = 0.25;
static const float kWindBendResponse = 0.04;
static const float kWindDetailAmplitude = 0.004;
static const float kWindMaxSpeed = 20.0;
static const float kWindDetailHeight = 1.0;

// One round of the PCG hash (Jarzynski and Olano 2020).
uint wind_pcg_hash(uint value) {
    const uint state = value * 747796405u + 2891336453u;
    const uint word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}

uint wind_grid_cell(float coordinate) {
    const float limit = 1073741824.0; // 2^30
    return uint(int(clamp(floor(coordinate * 64.0), -limit, limit)));
}

// scene_renderer::wind_phase: the per-plant phase in [0, 1) of the plant's origin.
float wind_phase(float3 origin) {
    const uint hash = wind_pcg_hash((wind_grid_cell(origin.x) * 0x8DA6B343u) ^
                                    (wind_grid_cell(origin.z) * 0xD8163841u));
    return float(hash >> 8u) * (1.0 / 16777216.0);
}

// scene_renderer::foliage_flexibility: the high 16 bits of the foliage word
// (InstanceData::reserved of a culled plant).
float foliage_flexibility(uint word) {
    return float(word >> 16u) / 65535.0;
}

// The gust, a wave that travels with the wind: from 1 to 1 + the gustiness.
float wind_gust_along(float3 place, float2 direction, float gustiness, float time) {
    const float gust_wave =
        0.5 + 0.5 * sin(kWindTwoPi * frac(kWindGustFrequency * time -
                                         dot(place.xz, direction) / kWindGustWavelength));
    return 1.0 + saturate(gustiness) * gust_wave;
}

// scene_renderer::wind_gust: `wind` as in wind_bend.
float wind_gust(float3 place, float4 wind, float time) {
    const float speed = length(wind.xz);
    return speed > 1.0e-4 ? wind_gust_along(place, wind.xz / speed, wind.w, time) : 1.0;
}

// scene_renderer::wind_bend: the bent world position of a plant vertex. `wind` is the wind's
// velocity (xyz, m/s) and gustiness (w), `time` the wind clock.
float3 wind_bend(float3 world_position, float3 origin, float flexibility, float4 wind, float time) {
    const float2 horizontal = wind.xz;
    const float speed = length(horizontal);
    const float flex = saturate(flexibility);
    const float3 relative = world_position - origin;
    const float height = max(relative.y, 0.0);
    if (!(speed > 1.0e-4) || !(flex > 0.0) || !(height > 0.0)) {
        return world_position;
    }
    const float2 direction = horizontal / speed;
    const float clamped_speed = min(speed, kWindMaxSpeed);
    const float phase = wind_phase(origin);

    const float sway = sin(kWindTwoPi * frac(kWindSwayFrequency * time + phase));
    const float gust = wind_gust_along(origin, direction, wind.w, time);
    const float strength = clamped_speed * kWindBendResponse * gust * (1.0 + kWindSwayAmount * sway);

    // Main bending (Sousa 2007), length from the origin restored.
    const float x = height * flex * kWindBendScale;
    const float base = x + 1.0;
    const float bend = base * base * base * base - base * base;
    float3 bent = relative;
    bent.x += direction.x * strength * bend;
    bent.z += direction.y * strength * bend;
    const float bent_length = length(bent);
    if (bent_length > 0.0) {
        bent *= length(relative) / bent_length;
    }

    // Detail flutter of the upper vertices.
    const float detail_phase =
        frac(kWindDetailFrequency * time + phase + dot(relative, float3(1.7, 2.3, 1.1)));
    const float amplitude =
        kWindDetailAmplitude * clamped_speed * flex * saturate(height / kWindDetailHeight);
    const float3 side = float3(-direction.y, 0.0, direction.x);
    bent += amplitude * (float3(0.0, 1.0, 0.0) * sin(kWindTwoPi * detail_phase) +
                         side * (0.5 * cos(kWindTwoPi * detail_phase)));
    return origin + bent;
}
