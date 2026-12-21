# The one stb_image implementation (header-only library). The asset database and the Vulkan
# backend both decode with it and neither links the other (ADR-0045 Decision 4).
find_package(Stb REQUIRED)

add_library(aurore_stb_image STATIC stb_image_impl.cpp)
target_include_directories(aurore_stb_image SYSTEM PUBLIC ${Stb_INCLUDE_DIR})
target_link_libraries(aurore_stb_image PRIVATE aurore_compiler_options)
