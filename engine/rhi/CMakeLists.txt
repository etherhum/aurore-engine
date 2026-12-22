add_library(aurore_rhi INTERFACE)
target_include_directories(aurore_rhi INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)
# The RHI borrows the platform's SDK-free native window descriptor (ADR-0047 Decision 2).
target_link_libraries(aurore_rhi INTERFACE aurore_core aurore_platform_common)
target_compile_features(aurore_rhi INTERFACE cxx_std_23)

if (NOT WIN32)
    return()
endif()

find_package(Vulkan REQUIRED)
find_package(VulkanMemoryAllocator CONFIG REQUIRED)

add_library(aurore_rhi_vulkan STATIC
    vulkan/src/vma_impl.cpp
    vulkan/src/vulkan_instance.cpp
    vulkan/src/vulkan_device_selection.cpp
    vulkan/src/vulkan_swapchain.cpp
    vulkan/src/vulkan_frame_commands.cpp
    vulkan/src/vulkan_frame_context.cpp
    vulkan/src/vulkan_timings.cpp
    vulkan/src/vulkan_barriers.cpp
    vulkan/src/vulkan_upload_service.cpp
    vulkan/src/vulkan_resources.cpp
    vulkan/src/vulkan_bindless_table.cpp
    vulkan/src/vulkan_pipeline.cpp
    vulkan/src/vulkan_vertex_input.cpp
    vulkan/src/vulkan_command_list.cpp
    vulkan/src/vulkan_bind_groups.cpp
    vulkan/src/vulkan_device.cpp
)

target_include_directories(aurore_rhi_vulkan
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/vulkan/src
)

# No public header since 0047:T013 removed the native-handle bridge, so Vulkan is a private link:
# what links the engine (the editor included) no longer inherits the Vulkan SDK.
target_link_libraries(aurore_rhi_vulkan
    PUBLIC
        aurore_rhi
    PRIVATE
        Vulkan::Vulkan
        aurore_stb_image
        GPUOpen::VulkanMemoryAllocator
)

target_compile_features(aurore_rhi_vulkan PUBLIC cxx_std_23)
target_link_libraries(aurore_rhi_vulkan PRIVATE aurore_compiler_options)
