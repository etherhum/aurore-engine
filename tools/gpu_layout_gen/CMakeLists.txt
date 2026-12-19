# The GPU layout generator (ADR-0043 Decision 3): a build-time tool, run by engine/gpu_layouts.
# It depends on no engine module, because engine modules include what it writes.
find_package(nlohmann_json CONFIG REQUIRED)

add_library(aurore_gpu_layout_gen_core STATIC layout_gen.cpp)
target_link_libraries(aurore_gpu_layout_gen_core
    PUBLIC nlohmann_json::nlohmann_json
    PRIVATE aurore_compiler_options)

add_executable(aurore_gpu_layout_gen main.cpp)
target_link_libraries(aurore_gpu_layout_gen PRIVATE aurore_gpu_layout_gen_core aurore_compiler_options)
