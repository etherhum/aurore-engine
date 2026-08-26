include(FetchContent)
set(FETCHCONTENT_QUIET OFF)

FetchContent_Declare(
    catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG        v3.7.1
)
FetchContent_MakeAvailable(catch2)

add_executable(aurore_tests
    smoke_test.cpp
    test_frame_allocator.cpp
    test_tracked_allocator.cpp
    test_job_system.cpp
    test_input.cpp
    test_rhi_types.cpp
    test_render_graph.cpp
    test_deletion_queue.cpp
)

target_link_libraries(aurore_tests
    PRIVATE
        aurore_engine
        aurore_compiler_options
        Catch2::Catch2WithMain
)

include(CTest)
include(Catch)
catch_discover_tests(aurore_tests)
