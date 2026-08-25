#pragma once

#include <cstdint>

#include <aurore/rhi/handles.hpp>

namespace aurore::rhi {

// Sentinel bindless slot index meaning "no texture" / invalid. Shaders
// never see this value — it is only used on the CPU side to detect
// missing/failed texture registration.
inline constexpr std::uint32_t kInvalidBindlessIndex = 0xFFFFFFFFu;

// A 2D texture registered into the engine's single global bindless
// descriptor set (classic Descriptor Indexing, spec 0003 Q2 — not
// VK_EXT_descriptor_heap). `bindless_index` is the slot this texture's
// combined image/sampler was written to in the descriptor array at
// binding 0, set 0; shaders receive this index via a push constant and
// index the array with it (using `nonuniformEXT`). Vulkan-free
// (ADR-0003) — the backend is solely responsible for translating this
// into `vkUpdateDescriptorSets` calls and `VkImageView`/`VkSampler`
// objects.
struct Texture {
    ImageHandle image;
    std::uint32_t bindless_index = kInvalidBindlessIndex;

    [[nodiscard]] constexpr bool valid() const noexcept {
        return image.valid() && bindless_index != kInvalidBindlessIndex;
    }
};

} // namespace aurore::rhi
