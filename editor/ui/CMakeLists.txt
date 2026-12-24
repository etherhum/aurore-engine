# The editor's ImGui renderer over the RHI (ADR-0047 Decision 3, 0047:T012). ImGui is linked here
# and by the editor executable only: editor core (image_registry.cpp, listed there) and the engine
# never link it (tests/layering.cmake).
add_library(aurore_editor_ui STATIC
    draw_translation.cpp
    ui_renderer.cpp
)

target_link_libraries(aurore_editor_ui
    PUBLIC
        aurore_editor_core
        aurore_engine_cpu
        imgui::imgui
    PRIVATE
        aurore_compiler_options
)

# The renderer owns its shaders and finds them in the build tree by default
# (UiRendererDesc::shader_directory).
aurore_compile_shaders(aurore_editor_ui
    ENTRY_POINT main
    SOURCES
        "${CMAKE_SOURCE_DIR}/shaders/ui.vert.slang"
        "${CMAKE_SOURCE_DIR}/shaders/ui.frag.slang"
        "${CMAKE_SOURCE_DIR}/shaders/ui_shape.vert.slang"
        "${CMAKE_SOURCE_DIR}/shaders/ui_shape.frag.slang"
)

target_compile_definitions(aurore_editor_ui
    PRIVATE
        AURORE_EDITOR_UI_SHADERS_DIR="${CMAKE_CURRENT_BINARY_DIR}/shaders"
)
