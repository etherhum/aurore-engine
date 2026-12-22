include("${VCPKG_ROOT_DIR}/triplets/arm64-osx.cmake")

# As x64-windows.cmake: only Jolt is instrumented, like the project that links it.
if(PORT STREQUAL "joltphysics")
    set(VCPKG_C_FLAGS "-fsanitize=address -fno-omit-frame-pointer")
    set(VCPKG_CXX_FLAGS "${VCPKG_C_FLAGS}")
    set(VCPKG_LINKER_FLAGS "-fsanitize=address")
endif()
