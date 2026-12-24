#Requires -Version 7.2
# Which host compiles a file. Dot-sourced by ci_change_scope.ps1, which selects the jobs of a change, and
# by verify_quality.ps1, which selects the units of a Mac analysis.

# The host that alone compiles this file, or 'both'. A file belongs here only if its name or directory
# says so and no target of the other host reads it. The [gpu] tests stay shared: M47 runs them on Metal.
function Get-PathPlatform([string]$Path) {
    if ($Path -match '[\x00-\x1f\x7f]') { return 'both' }
    if ($Path -cmatch '^engine/platform/src/win32_[a-z0-9_]+\.[ch]pp$' -or
        $Path -cmatch '^engine/platform/win32/include/aurore/platform/[a-z0-9_]+\.hpp$' -or
        $Path -cmatch '^engine/rhi/vulkan/src/[a-z0-9_]+\.[ch]pp$' -or
        $Path -cmatch '^(?:editor|engine/shader_system/src|tools/aurore_cli)/[a-z0-9_]+_win32\.[ch]pp$' -or
        $Path -cmatch '^tests/test_(?:automation_pipe|deletion_queue|gpu_timestamps|upload_service|vulkan_readback|vulkan_translation)\.cpp$' -or
        $Path -cmatch '^tests/vulkan_upload_bench\.hpp$') {
        return 'windows'
    }
    if ($Path -cmatch '^engine/platform/mac/src/[a-z0-9_]+\.(?:[ch]pp|mm)$' -or
        $Path -cmatch '^engine/platform/mac/include/aurore/platform/[a-z0-9_]+\.hpp$' -or
        $Path -cmatch '^engine/rhi/metal/src/[a-z0-9_]+\.(?:[ch]pp|mm)$' -or
        $Path -cmatch '^(?:editor|engine/shader_system/src|tools/aurore_cli)/[a-z0-9_]+_mac\.[ch]pp$' -or
        $Path -cmatch '^editor/automation_socket\.[ch]pp$' -or
        $Path -cmatch '^engine/shader_system/src/host_process_posix\.cpp$' -or
        $Path -cmatch '^samples/mac_platform_demo/main\.cpp$' -or
        $Path -cmatch '^tests/mac_(?:dialog|window)_driver\.(?:hpp|mm)$' -or
        $Path -cmatch '^tests/test_(?:automation_socket|imgui_platform|mac_file_dialog|metal_device|metal_library|metal_pipelines|metal_resources|metal_validation|metal_window|sdl_events|sdl_window)\.cpp$') {
        return 'mac'
    }
    return 'both'
}
