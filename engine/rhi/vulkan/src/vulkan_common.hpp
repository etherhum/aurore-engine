#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>

// Winspool defines this name as an ANSI/Unicode function macro.
#ifdef DeviceCapabilities
#undef DeviceCapabilities
#endif

#include <aurore/core/logging.hpp>
#include <aurore/rhi/error.hpp>

#include <stdexcept>
#include <string>
#include <vulkan/vulkan.h>
#include <vulkan/vulkan_win32.h>

namespace aurore::rhi {

// Throws the exception for a failed Vulkan call: DeviceLostError for a lost device, else
// std::runtime_error.
[[noreturn]] inline void throw_vulkan_error(VkResult result, const char* call) {
    const std::string message = std::string("Vulkan call failed: ") + call;
    if (result == VK_ERROR_DEVICE_LOST) {
        throw DeviceLostError(message);
    }
    throw std::runtime_error(message);
}

} // namespace aurore::rhi

#define VK_CHECK(expr)                                                                             \
    do {                                                                                           \
        const VkResult res__ = (expr);                                                             \
        if (res__ != VK_SUCCESS) {                                                                 \
            AURORE_LOG_FATAL("RHI", "Vulkan call failed (VkResult={}): {}",                        \
                             static_cast<int>(res__), #expr);                                      \
            ::aurore::rhi::throw_vulkan_error(res__, #expr);                                       \
        }                                                                                          \
    } while (false)
