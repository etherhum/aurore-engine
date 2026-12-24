#pragma once

#include <aurore/scene_renderer/quality.hpp>

#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

#include "frame_options.hpp"

namespace aurore::rhi {
class Device;
}

namespace aurore::editor {

class CommandRegistry;

// Session diagnostics for the CLI and other clients of the same registry.
void register_session_commands(CommandRegistry& commands, const rhi::Device& device,
                               const render_graph::TransientPool& transients);

struct QualityState {
    scene_renderer::QualityLevel level = scene_renderer::QualityLevel::High;
    RenderSize render_size{}; // of the viewport
};
// "view.quality": the level, and what the shadow map and the fog of every level take.
void register_quality_command(CommandRegistry& commands, std::function<QualityState()> state);

// Top-down sRGB rows.
struct CapturedView {
    RenderSize size;
    std::vector<std::uint8_t> rgba;
};

// Reads the submitted post-pass target on demand, after panel finish_frame.
using CaptureView = std::function<std::optional<CapturedView>()>;
void register_capture_command(CommandRegistry& commands, CaptureView capture);
// "editor.capture": the whole window, every panel included, with the same rules.
void register_window_capture_command(CommandRegistry& commands, CaptureView capture);

} // namespace aurore::editor
