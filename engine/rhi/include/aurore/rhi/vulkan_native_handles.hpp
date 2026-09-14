#pragma once

#include <aurore/rhi/command_list.hpp>
#include <aurore/rhi/device.hpp>

#include <cstdint>
#include <vulkan/vulkan.h>

// Narrow escape hatch for tool code (spec 0012-editor-shell) that must
// integrate with a third-party library requiring raw Vulkan handles
// (Dear ImGui's Vulkan backend). ADR-0003 ("no gameplay/engine code may
// call Vulkan directly") still applies to engine/gameplay code - this
// header exists specifically so a *tool* consuming the engine (the
// editor, not engine/gameplay code) can bridge to a library with no
// backend-agnostic integration story of its own. Deliberately kept
// separate from engine/rhi's backend-agnostic public headers
// (device.hpp, handles.hpp, etc., none of which include this or any
// Vulkan header) - this is additive surface on the concrete Vulkan
// backend only, not a change to the abstract RHI interface.
//
// Only the Vulkan backend implements native_handles()/
// command_buffer_handle() - both throw std::bad_cast if `device`/`cmd`
// were not created by the Vulkan backend. Currently the only backend
// exists, so this is always safe in practice; documented since
// ADR-0003 permits multiple backends in principle.
namespace aurore::rhi::vulkan {

struct NativeHandles {
    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice physical_device = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue graphics_queue = VK_NULL_HANDLE;
    std::uint32_t queue_family_index = 0;
    VkFormat swapchain_color_format = VK_FORMAT_UNDEFINED;
    std::uint32_t swapchain_image_count = 0;
};

[[nodiscard]] NativeHandles native_handles(Device& device);

// The raw VkImageView backing `image` (spec 0012-editor-shell T003 -
// the editor's viewport panel registers this with Dear ImGui's Vulkan
// backend via ImGui_ImplVulkan_AddTexture). `image` must have been
// created via this Device (any ImageHandle from Device::create_image).
[[nodiscard]] VkImageView image_view_handle(Device& device, ImageHandle image);

// The raw VkCommandBuffer currently being recorded by `cmd` (valid only
// during a Device::render_frame() callback, mirrors CommandList's own
// usage contract).
[[nodiscard]] VkCommandBuffer command_buffer_handle(CommandList& cmd);

} // namespace aurore::rhi::vulkan
