# The editor's own look and widgets (ADR-0054): panels use this library; ImGui and ImGuizmo stay
# below it and out of its headers.
add_library(aurore_editor_kit STATIC
    drag_drop.cpp
    fonts.cpp
    frame.cpp
    gizmo.cpp
    input.cpp
    layout.cpp
    menus.cpp
    paint.cpp
    style.cpp
    widgets.cpp
)

target_link_libraries(aurore_editor_kit
    PRIVATE
        aurore_editor_ui
        aurore_compiler_options
        imguizmo::imguizmo
)
