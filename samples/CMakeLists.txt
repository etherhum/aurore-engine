# Every other sample draws with Vulkan.
if (APPLE)
    add_subdirectory(mac_platform_demo)
    return()
endif()

add_subdirectory(platform_demo)
add_subdirectory(triangle_demo)
add_subdirectory(lighting_demo)
add_subdirectory(volume_demo)
add_subdirectory(atmosphere_check)
