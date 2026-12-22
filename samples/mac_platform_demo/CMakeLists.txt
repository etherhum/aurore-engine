# The Mac window and input backend alone: no graphics backend is linked (0047:T009).
add_executable(mac_platform_demo main.cpp)
target_link_libraries(mac_platform_demo PRIVATE aurore_platform aurore_compiler_options)
