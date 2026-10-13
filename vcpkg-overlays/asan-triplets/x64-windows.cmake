include("${VCPKG_ROOT_DIR}/triplets/x64-windows.cmake")

# Preserve ordinary settings for every dependency except the static Jolt
# linked into the instrumented Debug consumer (which maps imports to /MD).
if(PORT STREQUAL "joltphysics")
    set(VCPKG_BUILD_TYPE release)
    set(VCPKG_ENV_PASSTHROUGH AURORE_JOLT_ASAN_COMPILER AURORE_JOLT_VCPKG_ROOT)
    set(VCPKG_LOAD_VCVARS_ENV ON)
    set(VCPKG_CHAINLOAD_TOOLCHAIN_FILE "${CMAKE_CURRENT_LIST_DIR}/jolt-asan-toolchain.cmake")
    set(VCPKG_C_FLAGS "-fsanitize=address /clang:-fno-omit-frame-pointer")
    set(VCPKG_CXX_FLAGS "${VCPKG_C_FLAGS}")
endif()
