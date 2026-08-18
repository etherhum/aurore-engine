add_executable(platform_demo
    main.cpp
)

target_link_libraries(platform_demo
    PRIVATE
        aurore_engine
        aurore_compiler_options
)
