#pragma once

#include <aurore/rhi/descriptor.hpp>

#include <cstddef>
#include <cstdint>

namespace aurore::materials {

// GPU-side per-material parameter block (spec 0006, R1/R2). One
// `MaterialParams` is stored per allocated slot in the engine's single
// fixed-capacity material parameter storage buffer (kMaxMaterials,
// engine/rhi/vulkan/src/vulkan_descriptors.hpp) and selected in shaders
// by indexing that buffer with `material_index` (see the extended push
// constant, engine/rhi/vulkan/src/vulkan_pipeline.cpp).
//
// This is deliberately the *only* material parameter layout M6 defines
// (spec 0006's "single schema" non-goal) - enough to prove distinct
// materials render distinctly (differing color and/or differing bound
// texture), not a real PBR parameter set (Phase 7's job). Expect this
// struct to be revisited once Phase 7 defines the real PBR parameters.
//
// Layout is fixed at 32 bytes, std430-friendly (16-byte-aligned struct
// stride for an array of these in a storage buffer) - verify this
// empirically against the real shader-side declaration (via `slangc
// -target glsl`, mirroring M5 T012's technique) once a real shader
// consumes it (spec 0006 plan.md's "Risks" section), rather than
// assuming correctness from the C++ layout alone.
struct MaterialParams {
    float albedo[4] = {1.0F, 1.0F, 1.0F, 1.0F}; // rgba; alpha unused pre-PBR
    float roughness = 0.5F;
    float metallic = 0.0F;
    std::uint32_t albedo_texture_index = aurore::rhi::kInvalidBindlessIndex;
    std::uint32_t _padding = 0; // keeps 32-byte, std430-friendly stride
};

static_assert(sizeof(MaterialParams) == 32);
static_assert(offsetof(MaterialParams, albedo) == 0);
static_assert(offsetof(MaterialParams, roughness) == 16);
static_assert(offsetof(MaterialParams, metallic) == 20);
static_assert(offsetof(MaterialParams, albedo_texture_index) == 24);
static_assert(offsetof(MaterialParams, _padding) == 28);

} // namespace aurore::materials
