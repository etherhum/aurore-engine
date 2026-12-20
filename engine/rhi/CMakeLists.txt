find_package(Vulkan REQUIRED)
find_package(VulkanMemoryAllocator CONFIG REQUIRED)
find_package(Stb REQUIRED)

add_library(aurore_rhi STATIC
    vulkan/src/vma_impl.cpp
    vulkan/src/stb_image_impl.cpp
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
    vulkan/src/vulkan_native_handles.cpp
)

target_include_directories(aurore_rhi
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/vulkan/src
        ${Stb_INCLUDE_DIR}
)

target_link_libraries(aurore_rhi
    PUBLIC
        aurore_core
        Vulkan::Vulkan
    PRIVATE
        GPUOpen::VulkanMemoryAllocator
)

target_compile_features(aurore_rhi PUBLIC cxx_std_23)
target_link_libraries(aurore_rhi PRIVATE aurore_compiler_options)
