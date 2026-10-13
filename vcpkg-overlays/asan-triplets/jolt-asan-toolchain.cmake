if(NOT EXISTS "$ENV{AURORE_JOLT_ASAN_COMPILER}")
    message(FATAL_ERROR "Jolt ASan requires the configured consumer clang-cl compiler.")
endif()

set(CMAKE_C_COMPILER "$ENV{AURORE_JOLT_ASAN_COMPILER}" CACHE FILEPATH "" FORCE)
set(CMAKE_CXX_COMPILER "$ENV{AURORE_JOLT_ASAN_COMPILER}" CACHE FILEPATH "" FORCE)
# This is a Release /MD dependency; CMake's default Debug /MDd probe is not
# supported by LLVM ASan. Run the real compiler/link probes as Release too.
set(CMAKE_TRY_COMPILE_CONFIGURATION Release)

execute_process(
    COMMAND "${CMAKE_CXX_COMPILER}" /clang:-print-resource-dir
    RESULT_VARIABLE _jolt_resource_result
    OUTPUT_VARIABLE _jolt_resource_dir
    OUTPUT_STRIP_TRAILING_WHITESPACE
)
if(NOT _jolt_resource_result EQUAL 0 OR NOT _jolt_resource_dir)
    message(FATAL_ERROR "Cannot locate the matching Jolt ASan runtime.")
endif()
file(TO_CMAKE_PATH "${_jolt_resource_dir}/lib/windows" _jolt_runtime_dir)
foreach(_runtime asan_dynamic asan_dynamic_runtime_thunk)
    if(NOT EXISTS "${_jolt_runtime_dir}/clang_rt.${_runtime}-x86_64.lib")
        message(FATAL_ERROR "Missing Jolt ASan runtime ${_runtime}.")
    endif()
endforeach()

# Compiler/configuration probes must link with the same runtime as the final
# consumer; leave all compiler, ABI and STL annotation checks enabled.
set(VCPKG_LINKER_FLAGS
    "/INCREMENTAL:NO /INFERASANLIBS:NO /INCLUDE:__asan_seh_interceptor /LIBPATH:\"${_jolt_runtime_dir}\" \"${_jolt_runtime_dir}/clang_rt.asan_dynamic-x86_64.lib\" /WHOLEARCHIVE:\"${_jolt_runtime_dir}/clang_rt.asan_dynamic_runtime_thunk-x86_64.lib\"")
# CMake try_compile need not retain CMAKE_TOOLCHAIN_FILE. The exact root is
# passed with ABI tracking and survives both detection and nested probes.
include("$ENV{AURORE_JOLT_VCPKG_ROOT}/scripts/toolchains/windows.cmake")
