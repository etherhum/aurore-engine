#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <vulkan/vulkan.h>
#include <vulkan/vulkan_win32.h>

#include <aurore/core/logging.hpp>
#include <stdexcept>
#include <string>

#define VK_CHECK(expr)                                                                                 \
    do {                                                                                               \
        const VkResult res__ = (expr);                                                                 \
        if (res__ != VK_SUCCESS) {                                                                     \
            AURORE_LOG_FATAL("RHI", "Vulkan call failed (VkResult={}): {}", static_cast<int>(res__),  \
                             #expr);                                                                   \
            throw std::runtime_error(std::string("Vulkan call failed: ") + #expr);                    \
        }                                                                                              \
    } while (false)
