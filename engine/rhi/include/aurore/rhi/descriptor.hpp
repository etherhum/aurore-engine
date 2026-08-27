#pragma once

#include <aurore/rhi/handles.hpp>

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

// (set, binding) of the engine's single-instance scene lighting
// uniform buffer (spec 0007 T005) — a third binding in the same set 0
// descriptor set layout. Exactly one LightParams-sized buffer exists
// for the whole scene (not indexed/selected per-draw, unlike the
// texture array and material buffer above) — see spec 0007 plan.md for
// why this is a plain UNIFORM_BUFFER, not a storage buffer.
inline constexpr std::uint32_t kLightBufferDescriptorSet = 0;
inline constexpr std::uint32_t kLightBufferDescriptorBinding = 2;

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

} // namespace aurore::rhi
