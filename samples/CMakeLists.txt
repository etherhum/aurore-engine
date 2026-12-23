add_subdirectory(triangle_demo)

# The other samples wait for the parts of the Metal backend they draw with.
if (APPLE)
    add_subdirectory(mac_platform_demo)
    return()
endif()

add_subdirectory(platform_demo)
add_subdirectory(lighting_demo)
add_subdirectory(volume_demo)
add_subdirectory(atmosphere_check)
