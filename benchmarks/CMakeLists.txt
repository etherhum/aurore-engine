add_executable(aurore_bench_job_system
    bench_job_system.cpp
)

target_link_libraries(aurore_bench_job_system
    PRIVATE
        aurore_engine
        aurore_compiler_options
)

# The benchmark writes its baseline relative to the working directory it's
# run from; run it from the repository root (see docs/setup/toolchain.md).
