#pragma once

#include <aurore/rhi/device.hpp>

#include <format>
#include <string>

namespace aurore::editor {

// Preview and viewport share the device but only the latter belongs in Renderer.
[[nodiscard]] inline bool show_gpu_pass(const rhi::GpuPassTiming& pass) {
    return !pass.name.starts_with("Preview ");
}

[[nodiscard]] inline std::string gpu_duration(const rhi::GpuPassTiming& pass) {
    return pass.milliseconds ? std::format("{:.3f}", *pass.milliseconds) : "n/a";
}

} // namespace aurore::editor
