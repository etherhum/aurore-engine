#pragma once

#include <aurore/rhi/handles.hpp>
#include <aurore/rhi/types.hpp>

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

namespace aurore::rhi {

// Sentinel bindless slot index meaning "no texture" / invalid. Shaders
// never see this value — it is only used on the CPU side to detect
// missing/failed texture registration.
inline constexpr std::uint32_t kInvalidBindlessIndex = 0xFFFFFFFFu;

// The (set, binding) the engine's single global bindless combined-
// image/sampler array descriptor is created at (classic Descriptor
// Indexing, spec 0003 Q2 — not VK_EXT_descriptor_heap). This is the
// authoritative, single source of truth for that contract — the
// Vulkan backend (vulkan_descriptors.cpp) uses these constants instead
// of a hand-maintained `0` literal, and consumers of the shader system
// (T015, spec 0005) can validate a compiled shader's own reflection
// data against these same constants to catch a shader/RHI binding
// mismatch at load time instead of silently mis-rendering (see
// samples/textured_mesh_demo/main.cpp).
inline constexpr std::uint32_t kBindlessDescriptorSet = 0;
inline constexpr std::uint32_t kBindlessDescriptorBinding = 0;

// (set, binding) of the engine's single fixed-capacity material
// parameter storage buffer (spec 0006 T005) — a second binding in the
// same set 0 descriptor set layout as the bindless texture array
// above. Materials are selected by an index into this buffer (carried
// via the `material_index` push constant field, vulkan_pipeline.cpp),
// not by a separate descriptor per material — see spec 0006 research.md
// for why this differs from the texture array's one-descriptor-per-item
// model.
inline constexpr std::uint32_t kMaterialBufferDescriptorSet = 0;
inline constexpr std::uint32_t kMaterialBufferDescriptorBinding = 1;

// (set, binding) of the engine's per-light data storage buffer (spec
// 0008 T004 — replaces M7's single-instance LightParams uniform buffer
// at this same binding, per spec 0008's "replace, not extend"
// framing). A third binding in the same set 0 descriptor set layout,
// holding up to kMaxLights (engine/lighting/cluster_config.hpp) light
// entries, indexed by the light-culling compute pass and the fragment
// shader's per-cluster light index list — not a single-instance UBO
// like M7's LightParams was, since there can now be many lights (see
// spec 0008 research.md for why this is a storage buffer, not a
// uniform buffer).
inline constexpr std::uint32_t kLightBufferDescriptorSet = 0;
inline constexpr std::uint32_t kLightBufferDescriptorBinding = 2;

// (set, binding) of the light-culling compute pass's two GPU-internal
// output buffers (spec 0008 T004) — not author-facing/CPU-writable,
// written only by the compute pass and read only by the fragment
// shader. Fourth/fifth bindings in the same set 0 descriptor set
// layout:
// - kClusterRangeBufferDescriptorBinding: one `ClusterLightRange`
//   (offset, count) per cluster cell.
// - kLightIndexListBufferDescriptorBinding: flat `uint32` array of
//   light indices, sliced per cluster via the range buffer above.
inline constexpr std::uint32_t kClusterRangeBufferDescriptorSet = 0;
inline constexpr std::uint32_t kClusterRangeBufferDescriptorBinding = 3;
inline constexpr std::uint32_t kLightIndexListBufferDescriptorSet = 0;
inline constexpr std::uint32_t kLightIndexListBufferDescriptorBinding = 4;

// (set, binding) of the per-cascade shadow view-projection storage
// buffer (spec 0009 T009) - a fixed-capacity array of `ShadowCascadeData`
// entries (engine/shadows), re-uploaded once per frame (the camera
// moves every frame, no caching - spec.md's non-goals). Fifth binding
// in the same set 0 descriptor set layout, read by the fragment
// shader's cascade-selection/light-space-transform logic
// (`far_split_depth` comparison, `view_projection` matrix), mirrors
// the light data storage buffer's shape exactly (kLightBufferDescriptorBinding).
inline constexpr std::uint32_t kShadowCascadeBufferDescriptorSet = 0;
inline constexpr std::uint32_t kShadowCascadeBufferDescriptorBinding = 5;

// (set, binding) of the shadow map depth image array (spec 0009 T007) -
// a combined image/sampler binding, distinct from the bindless texture
// array at kBindlessDescriptorBinding above: this binding always refers
// to the one engine-wide shadow map array (a `texture2DArray` in the
// shader, sampled with a dedicated hardware-PCF comparison sampler,
// VK_COMPARE_OP_LESS + CLAMP_TO_BORDER with a max-depth border color -
// not the bindless array's linear/repeat default sampler), not an
// author-facing bindless slot. Seventh binding in the same set 0
// descriptor set layout (after kShadowCascadeBufferDescriptorBinding
// above). Populated at device-init time with the real shadow map image
// array (spec 0009 T009) - see VulkanDevice::shadow_map_image().
inline constexpr std::uint32_t kShadowMapArrayDescriptorSet = 0;
inline constexpr std::uint32_t kShadowMapArrayDescriptorBinding = 6;

// (set, binding) of the device-global HDR environment (ADR-0023 section 4, 0024:T001). Eighth,
// ninth and tenth bindings of the same set 0 layout, written like the shadow map (one engine-wide
// resource, not a bindless slot):
// - kEnvironmentSpecularDescriptorBinding: a `samplerCube` over the prefiltered specular chain
//   (the cube image handed to Device::bind_environment), sampled with a device-owned trilinear
//   clamp-to-edge sampler.
// - kEnvironmentBrdfLookupDescriptorBinding: a `Sampler2D` over the split-sum BRDF lookup, with
//   the same clamp-to-edge sampler (the shared bindless sampler repeats and would wrap the
//   lookup at its edges).
// - kEnvironmentParamsDescriptorBinding: a storage buffer of one EnvironmentParams record
//   (kEnvironmentParamsSize bytes), uploaded by Device::update_environment.
// Until an environment is bound the device keeps always-valid placeholders in all three (a 1 x 1
// cube, a 1 x 1 lookup and an all-zero record, whose `has_environment` word is 0).
inline constexpr std::uint32_t kEnvironmentSpecularDescriptorSet = 0;
inline constexpr std::uint32_t kEnvironmentSpecularDescriptorBinding = 7;
inline constexpr std::uint32_t kEnvironmentBrdfLookupDescriptorSet = 0;
inline constexpr std::uint32_t kEnvironmentBrdfLookupDescriptorBinding = 8;
inline constexpr std::uint32_t kEnvironmentParamsDescriptorSet = 0;
inline constexpr std::uint32_t kEnvironmentParamsDescriptorBinding = 9;

// Byte size of the EnvironmentParams record the RHI stores for the environment shader (the RHI
// deals only in raw bytes, ADR-0003): nine `vec4` of diffuse spherical-harmonic coefficients
// (144 B), one `vec4` {intensity, yaw_cos, yaw_sin, mip_count} (16 B) and one `uvec4` whose first
// word is the flags word with `has_environment` (16 B) = 176 B; 164 B of fields padded to 16 B
// alignment. The C++ and Slang structs and their agreement test are `lighting::EnvironmentParams`,
// `shaders/environment_params.slang` and `tests/test_shader_ports.cpp` (0024:T003).
inline constexpr std::size_t kEnvironmentParamsSize = 176;

// The leading bytes of the EnvironmentParams record that hold the nine diffuse coefficients (nine
// `vec4`, offset 0): the range Device::bind_environment_diffuse copies from a GPU buffer (ADR-0033
// section 2 amendment, 0035:T002b).
inline constexpr std::size_t kEnvironmentDiffuseShSize = 144;

// (set, binding) of the device-global atmosphere lookups (ADR-0033 section 2, 0035:T001). Bindings
// 10 to 13 of the same set 0 layout, written like the environment images (one engine-wide resource
// each, not a bindless slot, update-after-bind, visible to compute and fragment shaders), all
// combined image/samplers with the environment's clamp-to-edge trilinear sampler:
// - kAtmosphereTransmittanceDescriptorBinding: the transmittance lookup (`Sampler2D`).
// - kAtmosphereMultiScatteringDescriptorBinding: the multiple-scattering lookup (`Sampler2D`).
// - kAtmosphereSkyViewDescriptorBinding: the sky-view lookup (`Sampler2D`).
// - kAtmosphereAerialPerspectiveDescriptorBinding: the camera froxel volume (`Sampler3D`).
// Until an atmosphere is bound (Device::bind_atmosphere) the device keeps always-valid black
// placeholders in all four (three 1 x 1 2D images and one 1 x 1 x 2 3D image, the smallest
// SampledImageDesc 3D shape). Binding 14 (kAtmosphereParamsDescriptorBinding, 0035:T001a) holds
// the AtmosphereParams record.
inline constexpr std::uint32_t kAtmosphereTransmittanceDescriptorSet = 0;
inline constexpr std::uint32_t kAtmosphereTransmittanceDescriptorBinding = 10;
inline constexpr std::uint32_t kAtmosphereMultiScatteringDescriptorSet = 0;
inline constexpr std::uint32_t kAtmosphereMultiScatteringDescriptorBinding = 11;
inline constexpr std::uint32_t kAtmosphereSkyViewDescriptorSet = 0;
inline constexpr std::uint32_t kAtmosphereSkyViewDescriptorBinding = 12;
inline constexpr std::uint32_t kAtmosphereAerialPerspectiveDescriptorSet = 0;
inline constexpr std::uint32_t kAtmosphereAerialPerspectiveDescriptorBinding = 13;

// (set, binding) of the device-global AtmosphereParams record (ADR-0033 section 2, 0035:T001a):
// binding 14 of the same set 0 layout, a storage buffer of one AtmosphereParams record
// (kAtmosphereParamsSize bytes) uploaded by Device::update_atmosphere, written like the
// environment record (binding 9) but visible to compute and fragment shaders like bindings 10 to
// 13. Until updated the device keeps an all-zero record, whose flags word is 0 (no atmosphere).
inline constexpr std::uint32_t kAtmosphereParamsDescriptorSet = 0;
inline constexpr std::uint32_t kAtmosphereParamsDescriptorBinding = 14;

// Byte size of the AtmosphereParams record the RHI stores for the atmosphere shaders (the RHI
// deals only in raw bytes, ADR-0003): nine 16-byte rows = 144 B,
//   {bottom_radius, top_radius, rayleigh_exp_scale, mie_exp_scale},
//   {rayleigh_scattering xyz, mie_phase_g}, {mie_scattering xyz, ozone_center},
//   {mie_extinction xyz, ozone_half_width}, {ozone_absorption xyz, sun_angular_radius},
//   {ground_albedo xyz, flags (uint, bit 0 has_atmosphere)}, {sun_direction xyz, pad},
//   {sun_illuminance xyz, pad}, {camera_position xyz, pad}.
// The C++ and Slang structs and their agreement test are `lighting::AtmosphereParams`,
// `shaders/atmosphere_params.slang` and `tests/test_shader_ports.cpp` (0035:T001a).
inline constexpr std::size_t kAtmosphereParamsSize = 144;

// The images Device::bind_atmosphere makes the device-global atmosphere lookups. Each must come
// from create_sampled_image with Sampled usage: the first three single-layer, non-cube 2D images,
// `aerial_perspective` a 3D image (SampledImageDesc::depth > 1). A null handle selects that
// binding's placeholder.
struct AtmosphereImages {
    ImageHandle transmittance{};
    ImageHandle multi_scattering{};
    ImageHandle sky_view{};
    ImageHandle aerial_perspective{};
};

// (set, binding) of the device-global volumetric fog (ADR-0034 section 6, 0036:T002): bindings 15
// and 16 of the same set 0 layout, written like the atmosphere (update-after-bind, visible to
// compute and fragment shaders).
// - kFogVolumeDescriptorBinding: the integrated fog volume (`Sampler3D`, in-scattering rgb and
//   transmittance a, with the environment's clamp-to-edge trilinear sampler). Until a volume is
//   bound (Device::bind_fog) the device keeps an always-valid black 1 x 1 x 2 3D placeholder.
// - kFogParamsDescriptorBinding: a storage buffer of one FogParams record (kFogParamsSize bytes)
//   uploaded by Device::update_fog. Until updated the device keeps an all-zero record, whose flags
//   word is 0 (no fog).
inline constexpr std::uint32_t kFogVolumeDescriptorSet = 0;
inline constexpr std::uint32_t kFogVolumeDescriptorBinding = 15;
inline constexpr std::uint32_t kFogParamsDescriptorSet = 0;
inline constexpr std::uint32_t kFogParamsDescriptorBinding = 16;

// Byte size of the FogParams record the RHI stores for the fog shaders (raw bytes, ADR-0003): four
// 16-byte rows = 64 B, {albedo xyz, density}, {base_height, height_falloff, anisotropy,
// volumetric_distance}, {wind xyz, noise_strength}, {noise_scale, near_distance, slice_count
// (uint), flags (uint, bit 0 has_fog)}. The C++ and Slang structs and their agreement test are
// `lighting::FogParams`, `shaders/fog_params.slang` and `tests/test_shader_ports.cpp` (0036:T001a).
inline constexpr std::size_t kFogParamsSize = 64;

// (set, binding) of the device-global terrain layer record (ADR-0035 sections 2 and 6, 0037:T002a):
// binding 17 of the same set 0 layout, a storage buffer of one TerrainParams record
// (kTerrainParamsSize bytes) uploaded by Device::update_terrain, written like the fog record
// (binding 16) and visible to compute and fragment shaders like it. Until updated the device keeps
// an all-zero record, whose flags word is 0 (no terrain).
inline constexpr std::uint32_t kTerrainParamsDescriptorSet = 0;
inline constexpr std::uint32_t kTerrainParamsDescriptorBinding = 17;

// Byte size of the TerrainParams record the RHI stores for the terrain shader (raw bytes,
// ADR-0003): fourteen 16-byte rows = 224 B (per-layer texture indices, tiling, contrast, triplanar
// flags and fallback colours, then the weight map and the tiling-breakup constants). The C++ and
// Slang structs and their agreement test are `scene_renderer::TerrainParams`,
// `shaders/terrain_params.slang` and `tests/test_shader_ports.cpp` (0037:T002a).
inline constexpr std::size_t kTerrainParamsSize = 224;

// (set, binding) of the device-global vegetation record (ADR-0037 sections 3 and 8, 0038:T003):
// binding 18 of the same set 0 layout, a storage buffer of one VegetationParams record
// (kVegetationParamsSize bytes) uploaded by Device::update_vegetation, written like the terrain
// record (binding 17) and visible to compute and fragment shaders like it, and to vertex shaders
// (the plants' wind, 0038:T003a, and the grass blades, 0038:T003b). Until updated the device keeps
// an all-zero record (no views, so the culling pass places nothing).
inline constexpr std::uint32_t kVegetationParamsDescriptorSet = 0;
inline constexpr std::uint32_t kVegetationParamsDescriptorBinding = 18;

// Byte size of the VegetationParams record (raw bytes, ADR-0003): 41 16-byte rows = 656 B (the
// culling view-projections of the main view and up to four sun cascades, the camera position and
// fade fraction, the counts, the vegetation's entity, the byte offsets of the vegetation buffer's
// tables, the wind clock and wind of 0038:T003a, and the procedural grass block of 0038:T003b:
// densities, blade ranges, terrain placement, grid, grass-buffer offsets and the character's
// pushers). The C++ and Slang structs and their agreement
// test are `scene_renderer::VegetationParams`, `shaders/vegetation_params.slang` and
// `tests/test_shader_ports.cpp` (0038:T003).
inline constexpr std::size_t kVegetationParamsSize = 656;

// A 2D texture registered into the engine's single global bindless
// descriptor set (classic Descriptor Indexing, spec 0003 Q2 — not
// VK_EXT_descriptor_heap). `bindless_index` is the slot this texture's
// combined image/sampler was written to in the descriptor array at
// kBindlessDescriptorBinding, kBindlessDescriptorSet; shaders receive
// this index via a push constant and index the array with it (using
// `nonuniformEXT`/`NonUniformResourceIndex`). Vulkan-free (ADR-0003) —
// the backend is solely responsible for translating this into
// `vkUpdateDescriptorSets` calls and `VkImageView`/`VkSampler` objects.
struct Texture {
    ImageHandle image;
    std::uint32_t bindless_index = kInvalidBindlessIndex;

    [[nodiscard]] constexpr bool valid() const noexcept {
        return image.valid() && bindless_index != kInvalidBindlessIndex;
    }
};

// Largest texture side accepted by Device::create_texture (ADR-0021 section 1/3).
inline constexpr std::uint32_t kMaxTextureExtent = 8192;

// Describes a 2D RGBA8 texture created from caller-supplied pixels
// (Device::create_texture, ADR-0021 section 3). `format` is the colour-space
// role: R8G8B8A8_SRGB for colour data, R8G8B8A8_UNORM for linear data. With
// `generate_mips` the full chain is built by the backend.
struct TextureDesc {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    Format format = Format::R8G8B8A8_SRGB;
    bool generate_mips = false;
};

// Mip levels of a texture: floor(log2(max(w, h))) + 1 with a full chain, else 1.
[[nodiscard]] constexpr std::uint32_t texture_mip_levels(const TextureDesc& desc) noexcept {
    if (!desc.generate_mips) {
        return 1;
    }
    const std::uint32_t largest = std::max(desc.width, desc.height);
    return largest == 0 ? 1U : static_cast<std::uint32_t>(std::bit_width(largest));
}

// Returns nullptr when `desc` and a pixel span of `pixel_bytes` are acceptable to
// Device::create_texture, otherwise a static description of the first problem.
[[nodiscard]] constexpr const char* texture_desc_error(const TextureDesc& desc,
                                                       std::size_t pixel_bytes) noexcept {
    if (desc.format != Format::R8G8B8A8_SRGB && desc.format != Format::R8G8B8A8_UNORM) {
        return "format must be R8G8B8A8_SRGB or R8G8B8A8_UNORM";
    }
    if (desc.width == 0 || desc.height == 0) {
        return "extent must not be zero";
    }
    if (desc.width > kMaxTextureExtent || desc.height > kMaxTextureExtent) {
        return "extent exceeds kMaxTextureExtent";
    }
    if (pixel_bytes != static_cast<std::size_t>(desc.width) * desc.height * 4) {
        return "pixel span size must equal width * height * 4";
    }
    return nullptr;
}

// Largest array-layer count of a sampled image (Device::create_sampled_image).
inline constexpr std::uint32_t kMaxSampledImageLayers = 64;

// Faces of a cube image (SampledImageDesc::cube needs exactly this many array layers).
inline constexpr std::uint32_t kCubeFaceCount = 6;

// Bytes per texel of the only sampled-image format today, R16G16B16A16_SFLOAT.
inline constexpr std::size_t kSampledImageTexelBytes = 8;

// Largest width, height and depth of a 3D sampled image (SampledImageDesc::depth > 1, ADR-0033
// section 2). Raised from 256 to 2048 by 0036:T002c (KI-0021, ADR-0033 section 2 amendment) so a
// view-sized froxel volume of 8-pixel tiles covers any render target (kMaxTextureExtent / 8 =
// 1024). The Vulkan specification only guarantees 256 for maxImageDimension3D; desktop drivers
// report 2048 or more, and the backend refuses an extent above the device's own limit.
inline constexpr std::uint32_t kMaxVolumeExtent = 2048;

// Describes a GPU image created from caller-supplied or later-written data for sampling (and, with
// Storage usage, for writing by a compute job, Device::run_compute_job), outside the bindless
// texture table (ADR-0023 section 4, 0024:T001): an environment cube, its BRDF lookup, or any HDR
// 2D image. It takes no bindless slot and is released with Device::destroy_image.
//  - `mip_levels` counts the levels the image holds (a chain is never generated: the caller
//    supplies every level in `data`, or writes them later).
//  - `array_layers` is 1 for a 2D image, 6 for a cube; `cube` selects a cube view (exactly 6
//    layers, a square extent). A non-cube image with more than one layer is a 2D array.
//  - `usage` must contain Sampled and may add Storage, TransferSrc and TransferDst; attachment
//    usage is not supported. The backend adds TransferDst itself when `data` is supplied.
//  - `depth` > 1 makes a 3D image (ADR-0033 section 2, 0035:T001): one layer, one mip level, not
//    a cube, every edge at most kMaxVolumeExtent and the device's maxImageDimension3D (checked
//    by the backend, 0036:T002c). It is sampled with trilinear filtering through
//    a 3D view (`Sampler3D` / `Texture3D`) and, with Storage usage, written as a 3D storage image
//    (`RWTexture3D<float4>`). Its subresource range is always {mip 0, layer 0}. Depth 1 (the
//    default) is every 2D image above.
struct SampledImageDesc {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    Format format = Format::R16G16B16A16_SFLOAT;
    std::uint32_t mip_levels = 1;
    std::uint32_t array_layers = 1;
    bool cube = false;
    ImageUsage usage = ImageUsage::Sampled;
    std::uint32_t depth = 1;
};

// Edge of mip level `level` of an image whose base edge is `base`: max(1, base >> level).
[[nodiscard]] constexpr std::uint32_t sampled_image_mip_extent(std::uint32_t base,
                                                               std::uint32_t level) noexcept {
    const std::uint32_t shifted = level >= 32 ? 0U : base >> level;
    return shifted == 0 ? 1U : shifted;
}

// Levels of a full mip chain for a `width` x `height` base: floor(log2(max(w, h))) + 1 (1 for a
// zero extent, which sampled_image_desc_error rejects anyway).
[[nodiscard]] constexpr std::uint32_t sampled_image_full_chain(std::uint32_t width,
                                                               std::uint32_t height) noexcept {
    const std::uint32_t largest = std::max(width, height);
    return largest == 0 ? 1U : static_cast<std::uint32_t>(std::bit_width(largest));
}

// Bytes of the initial data of a sampled image: every mip level, mip-major, then every layer of a
// level in layer order, each layer tightly packed rows top-down (a 3D image: every depth slice in
// order, each slice rows top-down).
[[nodiscard]] constexpr std::size_t
sampled_image_data_bytes(const SampledImageDesc& desc) noexcept {
    std::size_t total = 0;
    for (std::uint32_t level = 0; level < desc.mip_levels; ++level) {
        total += static_cast<std::size_t>(sampled_image_mip_extent(desc.width, level)) *
                 sampled_image_mip_extent(desc.height, level) *
                 sampled_image_mip_extent(desc.depth, level) * desc.array_layers *
                 kSampledImageTexelBytes;
    }
    return total;
}

// Returns nullptr when `desc` and an initial-data span of `data_bytes` (0 for none) are
// acceptable to Device::create_sampled_image, otherwise a static description of the first problem.
[[nodiscard]] constexpr const char* sampled_image_desc_error(const SampledImageDesc& desc,
                                                             std::size_t data_bytes) noexcept {
    if (desc.format != Format::R16G16B16A16_SFLOAT) {
        return "format must be R16G16B16A16_SFLOAT";
    }
    if (desc.width == 0 || desc.height == 0) {
        return "extent must not be zero";
    }
    if (desc.width > kMaxTextureExtent || desc.height > kMaxTextureExtent) {
        return "extent exceeds kMaxTextureExtent";
    }
    if (desc.array_layers == 0 || desc.array_layers > kMaxSampledImageLayers) {
        return "array_layers must be in [1, kMaxSampledImageLayers]";
    }
    if (desc.cube && desc.array_layers != kCubeFaceCount) {
        return "a cube image needs exactly 6 array layers";
    }
    if (desc.cube && desc.width != desc.height) {
        return "a cube image must be square";
    }
    if (desc.depth == 0) {
        return "depth must not be zero";
    }
    if (desc.depth > 1) {
        if (desc.width > kMaxVolumeExtent || desc.height > kMaxVolumeExtent ||
            desc.depth > kMaxVolumeExtent) {
            return "a 3D image extent exceeds kMaxVolumeExtent";
        }
        // A cube needs six layers, so this also refuses a 3D cube.
        if (desc.array_layers != 1) {
            return "a 3D image needs exactly 1 array layer";
        }
        if (desc.mip_levels != 1) {
            return "a 3D image needs exactly 1 mip level";
        }
    }
    if (desc.mip_levels == 0 ||
        desc.mip_levels > sampled_image_full_chain(desc.width, desc.height)) {
        return "mip_levels must be in [1, the full chain of the extent]";
    }
    constexpr ImageUsage kAllowed = ImageUsage::Sampled | ImageUsage::Storage |
                                    ImageUsage::TransferSrc | ImageUsage::TransferDst;
    if (!has_flag(desc.usage, ImageUsage::Sampled)) {
        return "usage must contain Sampled";
    }
    if ((static_cast<std::uint32_t>(desc.usage) & ~static_cast<std::uint32_t>(kAllowed)) != 0) {
        return "usage may only add Storage, TransferSrc and TransferDst to Sampled";
    }
    if (data_bytes != 0 && data_bytes != sampled_image_data_bytes(desc)) {
        return "data size must be 0 or the mip-major, layer-major byte count of every level";
    }
    return nullptr;
}

// (set, binding) of the compute-job bindings (ADR-0023 section 4, 0024:T001a; extended by
// ADR-0033 section 2, 0035:T001). A blocking compute job (Device::run_compute_job) and an in-frame
// compute dispatch (CommandList::bind_compute_resources) see their resources through a dedicated
// second descriptor set, not through the update-after-bind set 0 (a storage-image binding there
// would add the descriptorBindingStorageImageUpdateAfterBind device requirement). Every compute
// pipeline layout is {set 0, this set}; the set is bound only while a job records or after a
// frame's bind_compute_resources, so the light-culling pass, which declares no set-1 binding, is
// unaffected. All bindings are compute-stage and partially bound: a slot the job does not name is
// simply unwritten.
// - kComputeJobSampledArrayBinding: a combined image/sampler over a 2D-array view (HLSL
//   `Texture2DArray`, a single layer is layer 0), sampled with the clamp-to-edge trilinear
//   sampler of the environment bindings; the image is in ComputeShaderReadOnly.
// - kComputeJobSampledCubeBinding: the same sampler over a cube view (`TextureCube`); the image
//   must be a cube.
// - kComputeJobStorageBinding: a storage image over one mip level, every layer
//   (`[format("rgba16f")] RWTexture2DArray<float4>`); the image is in ComputeWrite.
// - kComputeJobSampledVolumeBinding: the same sampler over a 3D view (`Texture3D`); the image
//   is a 3D image in ComputeShaderReadOnly.
// - kComputeJobStorageVolumeBinding: a storage image over mip 0 of a 3D image
//   (`[format("rgba16f")] RWTexture3D<float4>`); the image is in ComputeWrite.
// - kComputeJobStorageBufferBinding: a storage buffer range (`RWStructuredBuffer<T>` or
//   `RWByteAddressBuffer`).
inline constexpr std::uint32_t kComputeJobDescriptorSet = 1;
inline constexpr std::uint32_t kComputeJobSampledArrayBinding = 0;
inline constexpr std::uint32_t kComputeJobSampledCubeBinding = 1;
inline constexpr std::uint32_t kComputeJobStorageBinding = 2;
inline constexpr std::uint32_t kComputeJobSampledVolumeBinding = 3;
inline constexpr std::uint32_t kComputeJobStorageVolumeBinding = 4;
inline constexpr std::uint32_t kComputeJobStorageBufferBinding = 5;

// Required alignment of ComputeJobBufferOutput::offset: 256 bytes, the largest
// minStorageBufferOffsetAlignment the Vulkan specification allows, so a valid offset is valid on
// every device and the validation stays pure (no device limit to query).
inline constexpr std::size_t kComputeJobBufferOffsetAlignment = 256;

// Largest number of CommandList::bind_compute_resources calls one frame may record (each takes one
// descriptor set from that frame slot's pool, recycled when the slot begins again).
inline constexpr std::uint32_t kMaxComputeBindsPerFrame = 32;

// A run of mip levels of a sampled image that a compute job samples (every array layer: a cube
// contributes its six faces). An invalid `image` leaves the slot unused.
struct ComputeJobSampledInput {
    ImageHandle image{};
    std::uint32_t base_mip = 0;
    std::uint32_t mip_count = 1;
};

// One mip level (every array layer) of a sampled image created with Storage usage that a compute
// job writes.
struct ComputeJobStorageOutput {
    ImageHandle image{};
    std::uint32_t mip = 0;
};

// A byte range of a buffer created with BufferUsage::StorageBuffer that a compute job writes (and
// may read) at kComputeJobStorageBufferBinding. `offset` is a multiple of
// kComputeJobBufferOffsetAlignment; `size` 0 means the rest of the buffer from `offset`. An invalid
// `buffer` leaves the slot unused.
struct ComputeJobBufferOutput {
    BufferHandle buffer{};
    std::size_t offset = 0;
    std::size_t size = 0;
};

// What a compute job makes visible to the shader: at most one resource per binding above, so a job
// that needs different mip levels per dispatch (a downsample chain, a roughness chain) is one job
// per level. Every job needs at least one output: `storage`, `storage_volume` or `storage_buffer`.
struct ComputeJobDesc {
    ComputeJobSampledInput sampled_array{};
    ComputeJobSampledInput sampled_cube{};
    ComputeJobStorageOutput storage{};
    ComputeJobSampledInput sampled_volume{};
    ComputeJobStorageOutput storage_volume{};
    ComputeJobBufferOutput storage_buffer{};
};

// What a device knows about an image a job names, filled by the backend (and the stricter test
// fake) for the pure validation below. Only an image made by create_sampled_image is describable.
// `depth` > 1 is a 3D image.
struct ComputeJobImageInfo {
    bool cube = false;
    ImageUsage usage = ImageUsage::None;
    std::uint32_t mip_levels = 1;
    std::uint32_t array_layers = 1;
    std::uint32_t depth = 1;
};

// What a device knows about a buffer a job names (its byte size and usage).
struct ComputeJobBufferInfo {
    std::size_t size = 0;
    BufferUsage usage = BufferUsage::None;
};

// Returns nullptr when `desc` is acceptable to Device::run_compute_job and
// CommandList::bind_compute_resources, otherwise a static description of the first problem.
// `image_info_of(ImageHandle)` returns a std::optional<ComputeJobImageInfo> that is empty for an
// image that is not live or was not made by create_sampled_image; `buffer_info_of(BufferHandle)`
// returns a std::optional<ComputeJobBufferInfo> that is empty for a buffer that is not live. A
// sampled range and a storage mip of the same image must not share a subresource (one subresource
// cannot be both in the shader-read-only and the general layout), the one hazard a job cannot
// express. The 2D slots (sampled_array, sampled_cube, storage) refuse 3D images and the volume
// slots (sampled_volume, storage_volume) require them.
template <typename ImageInfoOf, typename BufferInfoOf>
[[nodiscard]] const char* compute_job_desc_error(const ComputeJobDesc& desc,
                                                 ImageInfoOf&& image_info_of,
                                                 BufferInfoOf&& buffer_info_of) {
    if (!desc.storage.image.valid() && !desc.storage_volume.image.valid() &&
        !desc.storage_buffer.buffer.valid()) {
        return "a compute job needs an output (storage, storage_volume or storage_buffer)";
    }

    struct OutputMessages {
        const char* missing;
        const char* shape;
        const char* usage;
        const char* mip;
    };
    const auto check_output = [&](const ComputeJobStorageOutput& output, bool want_volume,
                                  const OutputMessages& messages) -> const char* {
        if (!output.image.valid()) {
            return nullptr;
        }
        const std::optional<ComputeJobImageInfo> info = image_info_of(output.image);
        if (!info) {
            return messages.missing;
        }
        if ((info->depth > 1) != want_volume) {
            return messages.shape;
        }
        if (!has_flag(info->usage, ImageUsage::Storage)) {
            return messages.usage;
        }
        if (output.mip >= info->mip_levels) {
            return messages.mip;
        }
        return nullptr;
    };
    if (const char* error =
            check_output(desc.storage, false,
                         {.missing = "the storage output is not a live sampled image",
                          .shape = "the storage output must not be a 3D image",
                          .usage = "the storage output image was not created with Storage usage",
                          .mip = "the storage output mip lies outside the image"})) {
        return error;
    }
    if (const char* error = check_output(
            desc.storage_volume, true,
            {.missing = "the storage volume output is not a live sampled image",
             .shape = "the storage volume output is not a 3D image",
             .usage = "the storage volume output image was not created with Storage usage",
             .mip = "the storage volume output mip lies outside the image"})) {
        return error;
    }

    enum class Shape { Array, Cube, Volume };
    struct InputMessages {
        const char* missing;
        const char* shape;
        const char* range;
        const char* overlap;
    };
    const auto check_input = [&](const ComputeJobSampledInput& input, Shape shape,
                                 const InputMessages& messages) -> const char* {
        if (!input.image.valid()) {
            return nullptr;
        }
        const std::optional<ComputeJobImageInfo> info = image_info_of(input.image);
        if (!info) {
            return messages.missing;
        }
        const bool volume = info->depth > 1;
        if ((shape == Shape::Volume) != volume || (shape == Shape::Cube && !info->cube)) {
            return messages.shape;
        }
        if (input.mip_count == 0 || input.base_mip >= info->mip_levels ||
            input.mip_count > info->mip_levels - input.base_mip) {
            return messages.range;
        }
        // A volume input can only collide with the volume output, a 2D input with the 2D one.
        const ComputeJobStorageOutput& output =
            shape == Shape::Volume ? desc.storage_volume : desc.storage;
        if (input.image == output.image && input.base_mip <= output.mip &&
            output.mip - input.base_mip < input.mip_count) {
            return messages.overlap;
        }
        return nullptr;
    };
    if (const char* error = check_input(
            desc.sampled_array, Shape::Array,
            {.missing = "the sampled array input is not a live sampled image",
             .shape = "the sampled array input must not be a 3D image",
             .range = "the sampled array input's mip range lies outside the image",
             .overlap = "the sampled array input overlaps the storage output's mip level"})) {
        return error;
    }
    if (const char* error = check_input(
            desc.sampled_cube, Shape::Cube,
            {.missing = "the sampled cube input is not a live sampled image",
             .shape = "the sampled cube input is not a cube image",
             .range = "the sampled cube input's mip range lies outside the image",
             .overlap = "the sampled cube input overlaps the storage output's mip level"})) {
        return error;
    }
    if (const char* error =
            check_input(desc.sampled_volume, Shape::Volume,
                        {.missing = "the sampled volume input is not a live sampled image",
                         .shape = "the sampled volume input is not a 3D image",
                         .range = "the sampled volume input's mip range lies outside the image",
                         .overlap = "the sampled volume input is the storage volume output"})) {
        return error;
    }

    const ComputeJobBufferOutput& buffer = desc.storage_buffer;
    if (!buffer.buffer.valid()) {
        return nullptr;
    }
    const std::optional<ComputeJobBufferInfo> info = buffer_info_of(buffer.buffer);
    if (!info) {
        return "the storage buffer output is not a live buffer";
    }
    if (!has_flag(info->usage, BufferUsage::StorageBuffer)) {
        return "the storage buffer output was not created with StorageBuffer usage";
    }
    if (buffer.offset % kComputeJobBufferOffsetAlignment != 0) {
        return "the storage buffer output offset is not a multiple of "
               "kComputeJobBufferOffsetAlignment";
    }
    // Written as a difference so a huge size cannot overflow the sum.
    if (buffer.offset >= info->size || buffer.size > info->size - buffer.offset) {
        return "the storage buffer output range lies outside the buffer";
    }
    return nullptr;
}

// (set, binding) of the pass inputs of a full-screen graphics pass (ADR-0034 sections 2 and 6,
// 0036:T001): the images an earlier pass of the same frame rendered, read by a later pass's
// fragment shader. Every graphics pipeline layout is {set 0, this set} (like the compute set of
// compute pipelines), so binding it never disturbs set 0; a shader that declares nothing in set 1
// is unaffected. Both bindings are fragment-stage combined image samplers (nearest, clamp-to-edge)
// over the image's own whole view, partially bound, read with `Load` or sampled:
// - kPassInputColorBinding: a single-layer colour image made by Device::create_image with Sampled
//   usage (`Sampler2D<float4>`), in ShaderReadOnly.
// - kPassInputDepthBinding: a single-layer D32_SFLOAT image made by Device::create_image with
//   Sampled usage (`Sampler2D<float>`, the depth aspect), in ShaderReadOnly; the same extent as the
//   colour image.
// Each call of CommandList::bind_pass_inputs takes a fresh set from the frame slot's pool.
inline constexpr std::uint32_t kPassInputDescriptorSet = 1;
inline constexpr std::uint32_t kPassInputColorBinding = 0;
inline constexpr std::uint32_t kPassInputDepthBinding = 1;
inline constexpr std::uint32_t kMaxPassInputBindsPerFrame = 16;

// The images a full-screen pass reads (an invalid handle leaves that binding unwritten; the colour
// image is required).
struct PassInputs {
    ImageHandle color{};
    ImageHandle depth{};
};

// What a device knows about an image a pass names, filled by the backend (and the test fakes) for
// the pure validation below. Only an image made by Device::create_image is describable.
struct PassInputImageInfo {
    Format format = Format::Undefined;
    ImageUsage usage = ImageUsage::None;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t array_layers = 1;
};

// Returns nullptr when `inputs` are acceptable to CommandList::bind_pass_inputs, otherwise a static
// description of the first problem. `info_of(ImageHandle)` returns a
// std::optional<PassInputImageInfo> that is empty for an image that is not live or was not made by
// Device::create_image.
template <typename InfoOf>
[[nodiscard]] const char* pass_inputs_error(const PassInputs& inputs, InfoOf&& info_of) {
    if (!inputs.color.valid()) {
        return "a pass needs a colour input";
    }
    const std::optional<PassInputImageInfo> color = info_of(inputs.color);
    if (!color) {
        return "the colour input is not a live image made by create_image";
    }
    if (color->format == Format::D32_SFLOAT || color->format == Format::R32G32_UINT ||
        color->format == Format::Undefined) {
        return "the colour input must have a float colour format";
    }
    if (!has_flag(color->usage, ImageUsage::Sampled)) {
        return "the colour input was not created with Sampled usage";
    }
    if (color->array_layers != 1) {
        return "the colour input must have one layer";
    }
    if (!inputs.depth.valid()) {
        return nullptr;
    }
    const std::optional<PassInputImageInfo> depth = info_of(inputs.depth);
    if (!depth) {
        return "the depth input is not a live image made by create_image";
    }
    if (depth->format != Format::D32_SFLOAT) {
        return "the depth input must be D32_SFLOAT";
    }
    if (!has_flag(depth->usage, ImageUsage::Sampled)) {
        return "the depth input was not created with Sampled usage";
    }
    if (depth->array_layers != 1) {
        return "the depth input must have one layer";
    }
    if (depth->width != color->width || depth->height != color->height) {
        return "the depth input's extent differs from the colour input's";
    }
    return nullptr;
}

// The image-only form: no buffer is describable, so a job that names a storage buffer is refused
// ("the storage buffer output is not a live buffer"). Kept for callers that describe images only.
template <typename ImageInfoOf>
[[nodiscard]] const char* compute_job_desc_error(const ComputeJobDesc& desc,
                                                 ImageInfoOf&& image_info_of) {
    return compute_job_desc_error(desc, std::forward<ImageInfoOf>(image_info_of), [](BufferHandle) {
        return std::optional<ComputeJobBufferInfo>{};
    });
}

} // namespace aurore::rhi
