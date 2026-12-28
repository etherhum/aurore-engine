// punctual_light.slang - how much of a point light or a spot reaches a place (ADR-0058 Decision 3): the
// one falloff by distance and by angle. Included, never compiled alone. Its C++ twin is
// lighting/light_data.hpp, with the same names.
#ifndef AURORE_PUNCTUAL_LIGHT_SLANG
#define AURORE_PUNCTUAL_LIGHT_SLANG

import layouts.lighting;

// The windowed inverse square (Filament, UE4), which reaches zero at `range`.
float point_light_attenuation(float distance, float range) {
    const float dist_over_range = saturate(distance / max(range, 1e-4));
    const float window = dist_over_range * dist_over_range;
    return saturate(1.0 - window * window) * saturate(1.0 - window * window) /
           (distance * distance + 1.0);
}

// glTF's falloff between the two cones: 1 inside the inner one, 0 outside the outer one.
// `toward_light` is the unit vector from the place to the light.
float spot_light_falloff(LightData light, float3 toward_light) {
    const float edge =
        saturate(dot(light.direction, -toward_light) * light.cone_scale + light.cone_offset);
    return edge * edge;
}

float punctual_light_attenuation(LightData light, float3 toward_light, float distance) {
    float attenuation = point_light_attenuation(distance, light.range);
    if (light.type == kLightTypeSpot) {
        attenuation *= spot_light_falloff(light, toward_light);
    }
    return attenuation;
}

#endif
