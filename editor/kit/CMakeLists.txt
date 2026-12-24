# The editor's own look and widgets (ADR-0054): panels use this library; ImGui stays below it and
# out of its headers.
add_library(aurore_editor_kit STATIC
    fonts.cpp
    style.cpp
    widgets.cpp
)

target_link_libraries(aurore_editor_kit
    PRIVATE
        aurore_editor_ui
        aurore_compiler_options
)
