add_subdirectory(triangle_demo)

# The other samples come with the scene renderer on Metal (M48).
if (APPLE)
    add_subdirectory(mac_platform_demo)
    return()
endif()

add_subdirectory(platform_demo)
add_subdirectory(lighting_demo)
add_subdirectory(volume_demo)
add_subdirectory(atmosphere_check)
