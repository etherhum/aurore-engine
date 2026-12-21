add_executable(aurore_bench_job_system
    bench_job_system.cpp
)

target_link_libraries(aurore_bench_job_system
    PRIVATE
        aurore_core
        aurore_compiler_options
)

aurore_stage_jobs_runtime(aurore_bench_job_system)

add_executable(aurore_bench_physics_forest
    bench_physics_forest.cpp
)

target_link_libraries(aurore_bench_physics_forest
    PRIVATE
        aurore_simulation
        aurore_compiler_options
)

aurore_stage_jobs_runtime(aurore_bench_physics_forest)
