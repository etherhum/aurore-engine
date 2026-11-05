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
// 0022:T003a (ADR-0021 section 4) widened the record to 64 bytes for the five texture maps of a
// textured PBR material (base colour, normal, roughness, metallic, occlusion). The record is
// std430-friendly by construction: the first member is a float4 and there is no float3, so the
// array stride a shader computes equals sizeof(MaterialParams). The layout is kept by hand in four
// places: this struct, the Slang mirror in shaders/textured_mesh.frag.slang, the backend's
// kMaterialParamsStride and the C++ offset tests; tests/test_shader_ports.cpp additionally
// compares the offsets slangc reflects for the `materials` buffer with this struct, because a
// wrong shader-side layout reads every material but the first from the wrong offset.
//
// Each `*_texture` member is a bindless texture index or aurore::rhi::kInvalidBindlessIndex.
// The colour-space role of a map is a property of its slot, not of the file (ADR-0021 section 2):
// the base colour map is an sRGB texture, the others are linear data textures. An invalid index
// selects the slot's neutral value in the shader (flat normal; roughness, metallic and occlusion
// samples of 1, so the factors apply alone); an invalid base colour index falls back to the draw's
// push-constant texture, as before the maps existed.
struct MaterialParams {
    float albedo[4] = {1.0F, 1.0F, 1.0F, 1.0F}; // base colour factor, rgba
    float roughness = 0.5F;                     // perceptual roughness factor (times the map's G)
    float metallic = 0.0F;                      // metallic factor (times the map's B)
    float normal_scale = 1.0F;                  // multiplies the normal map's xy
    float occlusion_strength = 1.0F;            // 1 + strength * (sample - 1), ambient light only
    std::uint32_t base_color_texture = aurore::rhi::kInvalidBindlessIndex;
    std::uint32_t normal_texture = aurore::rhi::kInvalidBindlessIndex;
    std::uint32_t roughness_texture = aurore::rhi::kInvalidBindlessIndex;
    std::uint32_t metallic_texture = aurore::rhi::kInvalidBindlessIndex;
    std::uint32_t occlusion_texture = aurore::rhi::kInvalidBindlessIndex;
    std::uint32_t flags = 0; // reserved, must be 0
    std::uint32_t _padding[2] = {0, 0};
};

static_assert(sizeof(MaterialParams) == 64);
static_assert(offsetof(MaterialParams, albedo) == 0);
static_assert(offsetof(MaterialParams, roughness) == 16);
static_assert(offsetof(MaterialParams, metallic) == 20);
static_assert(offsetof(MaterialParams, normal_scale) == 24);
static_assert(offsetof(MaterialParams, occlusion_strength) == 28);
static_assert(offsetof(MaterialParams, base_color_texture) == 32);
static_assert(offsetof(MaterialParams, normal_texture) == 36);
static_assert(offsetof(MaterialParams, roughness_texture) == 40);
static_assert(offsetof(MaterialParams, metallic_texture) == 44);
static_assert(offsetof(MaterialParams, occlusion_texture) == 48);
static_assert(offsetof(MaterialParams, flags) == 52);
static_assert(offsetof(MaterialParams, _padding) == 56);

} // namespace aurore::materials
