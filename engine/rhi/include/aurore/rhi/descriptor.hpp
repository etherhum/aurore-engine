#pragma once

#include <aurore/rhi/handles.hpp>
#include <aurore/rhi/types.hpp>

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>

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

} // namespace aurore::rhi
