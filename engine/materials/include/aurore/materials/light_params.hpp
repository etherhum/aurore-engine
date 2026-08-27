#pragma once

#include <cstddef>

namespace aurore::materials {

// GPU-side scene lighting data for M7 (spec 0007 R3/R4): exactly one
// hardcoded directional light plus a constant ambient color. Bound via
// a small, single-instance UNIFORM_BUFFER (not a storage buffer array -
// there is exactly one light for the whole scene, unlike
// MaterialParams' per-material array), created once at device-init
// time and updated only via Device::update_light() (never per-frame in
// M7 - no light-editing UI exists, that is Phase 11 territory).
//
// Deliberately NOT designed to scale to Phase 8's multi-light/
// clustered needs - Phase 8 is expected to REPLACE this struct
// (and its single-instance buffer), not extend it, mirroring the same
// "small, scoped, not speculative" precedent already used for the
// Phase 4/4b split and M6's material schema (see spec 0007's
// Motivation section).
//
// Layout must satisfy std140 uniform-buffer alignment rules (stricter
// than MaterialParams' std430 storage-buffer rules): each `vec3` has a
// 16-byte base alignment, hence the explicit padding floats below.
// Verify empirically against the real shader-side declaration (via
// `slangc -target glsl`, mirroring M5 T012/M6 T007's technique) once a
// real shader consumes it, rather than assuming correctness from the
// C++ layout alone.
struct LightParams {
    float direction[3] = {0.0F, -1.0F, 0.0F}; // world-space, normalized
    float _pad0 = 0.0F;
    float color[3] = {1.0F, 1.0F, 1.0F}; // unmultiplied light color
    float intensity = 1.0F;
    float ambient_color[3] = {0.03F, 0.03F, 0.03F}; // constant ambient term
    float _pad1 = 0.0F;
};

static_assert(sizeof(LightParams) == 48);
static_assert(offsetof(LightParams, direction) == 0);
static_assert(offsetof(LightParams, _pad0) == 12);
static_assert(offsetof(LightParams, color) == 16);
static_assert(offsetof(LightParams, intensity) == 28);
static_assert(offsetof(LightParams, ambient_color) == 32);
static_assert(offsetof(LightParams, _pad1) == 44);

} // namespace aurore::materials
